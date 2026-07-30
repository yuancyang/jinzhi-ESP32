#ifndef INKSIGHT_BLE_H
#define INKSIGHT_BLE_H

#include <Arduino.h>

// ── BLE UUIDs (Nordic UART Service) ────────────────────────────────────
// 使用 Nordic UUID，兼容 nRF Connect 和多数手机 App
#define BLE_UUID_SVC           "6E400001-B5A3-F393-E0A9-E50E24DCCA9E"
#define BLE_UUID_RX            "6E400002-B5A3-F393-E0A9-E50E24DCCA9E"  // 写入特征
#define BLE_UUID_TX            "6E400003-B5A3-F393-E0A9-E50E24DCCA9E"  // 通知特征

// ── BLE 设备名称 ────────────────────────────────────────────────────────
#define BLE_DEVICE_NAME        "InkSight-Mistake"
#define BLE_MANUFACTURER       "InkSight"

// ── 错题数据接收回调 ────────────────────────────────────────────────────
// 当通过 BLE 接收到完整的错题数据时调用此回调
typedef void (*MistakeReceivedCallback)(const uint8_t *data, size_t len);

// ── BLE 状态枚举 ────────────────────────────────────────────────────────────
enum class BleState : uint8_t {
    OFF,        // BLE 关闭
    ADVERTISING,// 广播中（等待连接）
    CONNECTED   // 已连接
};

// ── BLE 初始化和控制 ───────────────────────────────────────────────────────

// 初始化 BLE 模块
// 必须在 setup() 中调用
void bleInit();

// 开始广播（可被手机发现）
void bleStartAdvertising();

// 停止广播
void bleStopAdvertising();

// 断开当前连接
void bleDisconnect();

// ── BLE 状态查询 ───────────────────────────────────────────────────────────

// 获取当前 BLE 状态
BleState bleGetState();

// 检查是否已连接
bool bleIsConnected();

// 获取已连接设备的数量（通常为 0 或 1）
int bleGetConnectedCount();

// ── 数据发送 ───────────────────────────────────────────────────────────────

// 发送数据到已连接的设备
// 返回: 成功发送的字节数，-1 表示失败
int bleSend(const uint8_t *data, size_t len);

// 发送字符串（便捷函数）
int bleSend(const String &str);

// 发送带换行的字符串
int bleSendln(const String &str);

// ── 回调设置 ───────────────────────────────────────────────────────────────

// 设置错题接收回调
// 当接收到完整的错题数据包时调用
void bleSetMistakeCallback(MistakeReceivedCallback callback);

// ── 主循环处理 ─────────────────────────────────────────────────────────────

// 在 loop() 中调用，处理 BLE 事件
// 必须在主循环中定期调用以保持 BLE 连接活跃
void bleLoop();

// ── 配对信息存储（NVS）──────────────────────────────────────────────────────

// 清除所有配对信息
void bleClearBonding();

// 获取已配对设备数量
int bleGetBondedCount();

// ── 调试和诊断 ─────────────────────────────────────────────────────────────

// 打印 BLE 连接信息（设备地址、RSSI 等）
void blePrintConnectionInfo();

#endif // INKSIGHT_BLE_H
