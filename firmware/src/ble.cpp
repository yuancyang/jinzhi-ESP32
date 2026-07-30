// InkSight Mistake Book - BLE Module
// 蓝牙低功耗通信模块，用于接收手机 App 推送的错题数据

#include "ble.h"
#include <NimBLEDevice.h>
#include <NimBLEServer.h>
#include <NimBLEUtils.h>
#include <NimBLECharacteristic.h>

// ── 全局变量 ───────────────────────────────────────────────────────────────

static BleState bleState = BleState::OFF;
static NimBLEServer *pServer = nullptr;
static NimBLECharacteristic *pTxCharacteristic = nullptr;
static bool deviceConnected = false;
static bool oldDeviceConnected = false;
static uint16_t connectionHandle = BLE_HS_CONN_HANDLE_NONE;
static MistakeReceivedCallback mistakeCallback = nullptr;

// ── 接收缓冲区和重组 ───────────────────────────────────────────────────────
#define RECV_BUFFER_SIZE 16384  // 最大接收数据包大小（16KB，足够存储 BMP）
static uint8_t recvBuffer[RECV_BUFFER_SIZE];
static size_t recvLen = 0;
static size_t recvExpectedLen = 0;
static unsigned long lastRecvTime = 0;
#define RECV_TIMEOUT_MS 1000  // Windows BLE 写入确认可能较慢，1s 无数据才认为包结束
#define MISTAKE_WIRE_HEADER_SIZE 36

static uint16_t readWireLe16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static uint32_t readWireLe32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

// ── Server 回调函数 ─────────────────────────────────────────────────────────

class ServerCallbacks : public NimBLEServerCallbacks {
    void onConnect(NimBLEServer *pServer, ble_gap_conn_desc *desc) {
        deviceConnected = true;
        connectionHandle = desc->conn_handle;
        bleState = BleState::CONNECTED;
        Serial.printf("[BLE] Device connected! Handle: %d\n", desc->conn_handle);

        // 打印连接信息
        const uint8_t *remote_addr = desc->peer_ota_addr.val;
        Serial.printf("[BLE] Remote address: %02X:%02X:%02X:%02X:%02X:%02X\n",
                      remote_addr[5], remote_addr[4], remote_addr[3],
                      remote_addr[2], remote_addr[1], remote_addr[0]);
    }

    void onDisconnect(NimBLEServer *pServer) {
        deviceConnected = false;
        connectionHandle = BLE_HS_CONN_HANDLE_NONE;
        bleState = BleState::ADVERTISING;
        Serial.println("[BLE] Device disconnected");
        // 重新开始广播
        pServer->startAdvertising();
    }
};

// ── Characteristic 回调函数 ───────────────────────────────────────────────────

class CharacteristicCallbacks : public NimBLECharacteristicCallbacks {
    void onWrite(NimBLECharacteristic *pCharacteristic, ble_gap_conn_desc *desc) {
        std::string value = pCharacteristic->getValue();
        if (value.length() > 0) {
            Serial.printf("[BLE] Received %d bytes (total buffer: %d)\n",
                         value.length(), recvLen + value.length());

            // 检查缓冲区是否有足够空间
            if (recvLen + value.length() <= RECV_BUFFER_SIZE) {
                // 复制数据到接收缓冲区
                memcpy(recvBuffer + recvLen, value.data(), value.length());
                recvLen += value.length();
                lastRecvTime = millis();
                if (recvExpectedLen == 0 && recvLen >= MISTAKE_WIRE_HEADER_SIZE &&
                    memcmp(recvBuffer, "IMS1", 4) == 0) {
                    const uint32_t qSize = readWireLe32(recvBuffer + 8);
                    const uint32_t aSize = readWireLe32(recvBuffer + 12);
                    const uint16_t categoryLen = readWireLe16(recvBuffer + 16);
                    recvExpectedLen = MISTAKE_WIRE_HEADER_SIZE +
                                      categoryLen + qSize + aSize;
                    if (recvExpectedLen > RECV_BUFFER_SIZE) {
                        Serial.printf("[BLE] Declared packet too large: %d\n",
                                      recvExpectedLen);
                        recvLen = 0;
                        recvExpectedLen = 0;
                    }
                }
            } else {
                Serial.println("[BLE] Receive buffer overflow, resetting");
                recvLen = 0;
                recvExpectedLen = 0;
            }
        }
    }

    void onSubscribe(NimBLECharacteristic *pCharacteristic, ble_gap_conn_desc *desc, uint16_t subValue) {
        if (subValue == 1) {
            Serial.println("[BLE] Client subscribed to notifications");
        } else {
            Serial.println("[BLE] Client unsubscribed");
        }
    }
};

static CharacteristicCallbacks charCallbacks;

// ── BLE 初始化 ───────────────────────────────────────────────────────────────

void bleInit() {
    Serial.println("[BLE] Initializing BLE...");

    // 初始化 NimBLE 设备
    NimBLEDevice::init(BLE_DEVICE_NAME);

    // 设置发射功率（可选：提高连接稳定性）
    NimBLEDevice::setPower(ESP_PWR_LVL_P9); // +9dBm

    // 创建 BLE 服务器
    pServer = NimBLEDevice::createServer();
    pServer->setCallbacks(new ServerCallbacks());

    // 创建 Nordic UART Service
    NimBLEService *pService = pServer->createService(BLE_UUID_SVC);

    // 创建 TX 特征（设备 → 手机，Notify）
    pTxCharacteristic = pService->createCharacteristic(
        BLE_UUID_TX,
        NIMBLE_PROPERTY::NOTIFY
    );

    // 创建 RX 特征（手机 → 设备，Write）
    NimBLECharacteristic *pRxCharacteristic = pService->createCharacteristic(
        BLE_UUID_RX,
        NIMBLE_PROPERTY::WRITE | NIMBLE_PROPERTY::WRITE_NR
    );
    pRxCharacteristic->setCallbacks(&charCallbacks);

    // 启动服务
    pService->start();

    bleState = BleState::OFF;
    Serial.println("[BLE] BLE initialized successfully");
}

// ── 广播控制 ─────────────────────────────────────────────────────────────────

void bleStartAdvertising() {
    if (bleState == BleState::ADVERTISING || bleState == BleState::CONNECTED) {
        Serial.println("[BLE] Already advertising or connected");
        return;
    }

    Serial.println("[BLE] Starting advertising...");

    // 创建广播数据
    NimBLEAdvertising *pAdvertising = pServer->getAdvertising();
    pAdvertising->reset();
    pAdvertising->addServiceUUID(BLE_UUID_SVC);
    pAdvertising->setScanResponse(true);
    pAdvertising->setName(BLE_DEVICE_NAME);

    // 开始广播
    pServer->startAdvertising();
    bleState = BleState::ADVERTISING;

    Serial.println("[BLE] Advertising started");
}

void bleStopAdvertising() {
    if (bleState == BleState::OFF || bleState == BleState::CONNECTED) {
        return;
    }

    pServer->stopAdvertising();
    bleState = BleState::OFF;
    Serial.println("[BLE] Advertising stopped");
}

void bleDisconnect() {
    if (bleState == BleState::CONNECTED && connectionHandle != BLE_HS_CONN_HANDLE_NONE) {
        pServer->disconnect(connectionHandle);
        Serial.println("[BLE] Disconnected by request");
    }
}

// ── 状态查询 ─────────────────────────────────────────────────────────────────

BleState bleGetState() {
    return bleState;
}

bool bleIsConnected() {
    return deviceConnected;
}

int bleGetConnectedCount() {
    return deviceConnected ? 1 : 0;
}

// ── 数据发送 ─────────────────────────────────────────────────────────────────

int bleSend(const uint8_t *data, size_t len) {
    if (!deviceConnected || !pTxCharacteristic) {
        return -1;
    }

    // NimBLE 自动处理 MTU 分片
    pTxCharacteristic->setValue(data, len);
    pTxCharacteristic->notify();

    return len;
}

int bleSend(const String &str) {
    return bleSend((const uint8_t*)str.c_str(), str.length());
}

int bleSendln(const String &str) {
    return bleSend(str + "\n");
}

// ── 回调设置 ─────────────────────────────────────────────────────────────────

void bleSetMistakeCallback(MistakeReceivedCallback callback) {
    mistakeCallback = callback;
}

// ── 主循环处理 ───────────────────────────────────────────────────────────────

void bleLoop() {
    // 处理连接状态变化
    if (deviceConnected && !oldDeviceConnected) {
        oldDeviceConnected = deviceConnected;
        Serial.println("[BLE] First connection detected");
    }

    if (!deviceConnected && oldDeviceConnected) {
        oldDeviceConnected = deviceConnected;
        // 重新开始广播
        bleStartAdvertising();
    }

    // 检查接收超时 - 处理数据包重组
    const bool lengthComplete =
        recvExpectedLen > 0 && recvLen == recvExpectedLen;
    const bool timedOut =
        recvLen > 0 && (millis() - lastRecvTime > RECV_TIMEOUT_MS);
    if (lengthComplete || timedOut) {
        Serial.printf("[BLE] Packet complete: %d bytes\n", recvLen);

        // 调用错题接收回调
        if (mistakeCallback) {
            mistakeCallback(recvBuffer, recvLen);
        } else {
            Serial.println("[BLE] No callback registered, data discarded");
        }

        // 重置接收缓冲区
        recvLen = 0;
        recvExpectedLen = 0;
    }
}

// ── 配对信息管理 ─────────────────────────────────────────────────────────────

void bleClearBonding() {
    NimBLEDevice::deleteAllBonds();
    Serial.println("[BLE] All bonding info cleared");
}

int bleGetBondedCount() {
    int count = 0;
    // NimBLE 没有直接的 API 获取已配对设备数量
    // 这只是一个占位实现
    return count;
}

// ── 调试和诊断 ───────────────────────────────────────────────────────────────

void blePrintConnectionInfo() {
    if (!deviceConnected) {
        Serial.println("[BLE] No active connection");
        return;
    }

    // 获取连接信息
    // NimBLE 的连接信息通过回调获取，这里打印基本信息
    Serial.println("[BLE] Connection active");
    Serial.printf("[BLE] State: %s\n",
                  bleState == BleState::CONNECTED ? "Connected" : "Advertising");
}
