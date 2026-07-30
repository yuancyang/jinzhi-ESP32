# InkSight 错题本项目 - 交接文档

## 项目概述

基于 InkSight 电子墨水屏项目改造的错题本设备。通过手机 BLE 推送错题到 ESP32-WROOM32E 设备，支持硬件按键操作浏览。

**当前状态**：基础框架已完成，BLE 推送和图片显示功能基本可用。

---

## 已完成工作

### 1. 硬件配置

**芯片**：ESP32-WROOM32E
**屏幕**：中景园 4.2" SSD1683 黑白电子墨水屏 (400×300)
**USB**：CH343 (COM5)

**按键定义** (firmware/src/config.h):
- `PIN_MISTAKE_NEXT = 4` - 下一题
- `PIN_MISTAKE_PREV = 21` - 上一题
- `PIN_MISTAKE_ANSWER = 32` - 显示答案
- `PIN_MISTAKE_SCROLL = 5` - 掌握确认
- `PIN_CFG_BTN = 0` - 配置键

### 2. 编译配置

**目标环境**：`mistake_book_wroom32e`

**编译结果**：
- RAM: 36.3% (118,932 / 327,680 bytes)
- Flash: 72.0% (1,414,777 / 1,966,080 bytes)

**关键依赖**：
- `NimBLE-Arduino@1.4.3` - BLE 通信
- `GxEPD2@1.6.9` - 电子墨水屏驱动
- `LittleFS` - 文件系统

### 3. 核心功能实现

#### 3.1 BLE 通信 (firmware/src/ble.cpp/h)

**已完成**：
- Nordic UART Service (UUID: 6E400001-B5A3-F393-E0A9-E50E24DCCA9E)
- 设备名：InkSight-Mistake
- 多包重组（16KB 缓冲区，100ms 超时）
- 连接/断开回调
- 数据接收回调接口

**协议**：
- 无头部协议，手机 App 直接发送 BMP 图片数据
- 接收超时后触发回调

#### 3.2 错题存储 (firmware/src/mistake_storage.cpp/h)

**文件结构**：
```
/mistakes/
  ├── index.json      # 索引文件
  ├── item_1.bin      # 错题数据
  ├── item_2.bin
  └── ...
```

**数据结构** (firmware/src/mistake.h):
```cpp
struct MistakeHeader {
    char magic[4];        // "IMS1"
    uint16_t w;           // 题目图片宽度
    uint16_t h;           // 题目图片高度
    uint32_t q_size;      // 题目 BMP 大小
    uint32_t a_size;      // 答案 BMP 大小
    uint16_t c_len;       // 分类长度
    uint8_t  difficulty;  // 难度
    uint8_t  flags;       // 标志位
    uint32_t timestamp;   // 时间戳
    uint8_t  reserved[10];
};

struct MistakeItem {
    MistakeHeader header;
    String category;
    uint8_t *q_image;     // 题目图片
    uint8_t *a_image;     // 答案图片
    size_t q_image_len;
    size_t a_image_len;
    int index;
    bool reviewed;
    int mastery;          // 0=未标记, 1=不会, 2=模糊, 3=掌握
    uint32_t id;
};
```

**已完成功能**：
- 保存/加载/删除错题
- 掌握程度更新
- 复习次数统计
- 索引持久化（JSON 解析）
- 默认错题种子

#### 3.3 显示模式 (firmware/src/mistake_mode.cpp/h)

**当前状态**：图片直接 memcpy 显示，方向问题已由用户修改解决

**显示逻辑**：
- 题目和答案都是全屏显示（400×300）
- 直接复制 1bpp BMP 数据到 imgBuf
- 通过 epdDisplay() 刷新屏幕

**按键功能**：
- 下一题：加载并显示下一道错题
- 上一题：加载并显示上一道错题
- 显示答案：切换显示答案图片
- 掌握确认：标记为掌握并进入下一题

#### 3.4 主程序集成 (firmware/src/main.cpp)

**启动流程**：
1. 初始化 LittleFS
2. 调用 `mistakeSeedDefaultsIfEmpty()` 添加默认错题
3. 初始化 BLE 并注册回调
4. 配置按键为输入上拉
5. 如果有错题，进入错题模式；否则显示 BLE 等待页

**BLE 接收回调**：
```cpp
static void onMistakeReceived(const uint8_t *data, size_t len)
```
- 解析 MistakeHeader
- 读取分类、题目图片、答案图片
- 调用 `mistakeSave()` 保存

---

## 当前存在的问题

### 1. 图片显示方向问题 ⚠️

**状态**：用户已修改代码，当前使用直接 memcpy

**位置**：`firmware/src/mistake_mode.cpp`
- 第 72-73 行：题目图片直接 memcpy
- 第 123-124 行：答案图片直接 memcpy

**注释的代码**（第 74-95 行和第 125-143 行）：
- 包含水平翻转、位序反转、垂直翻转的逻辑
- 这些代码已被 return 语句跳过，不再执行

**建议**：如果需要调整方向，取消注释下面的代码并删除 return 语句

### 2. BLE 数据协议未标准化

**当前状态**：
- 设备端期望接收原始 BMP 数据（无头部）
- 手机端需要按此格式发送
- 没有完整的错题数据协议（包含头部、分类等）

**需要定义**：
- 错题推送协议（包含题目、答案、分类的完整结构）
- 图片格式规范（BMP vs 原始 1bpp）
- 数据包分片规范

### 3. 默认错题种子过于简单

**当前实现**：
- 只创建一条 ASCII 欢迎信息
- 使用 drawText() 绘制英文文字
- 不是真正的错题数据

**位置**：`firmware/src/mistake_storage.cpp` 的 `mistakeSeedDefaultsIfEmpty()`

### 4. 索引 JSON 解析不完整

**位置**：`firmware/src/mistake_storage.cpp` 的 `loadIndex()`

**问题**：
- 简化的 JSON 解析器只能处理基本格式
- 如果 JSON 格式变化可能解析失败

---

## BLE 协议说明

### 当前设备端期望

手机 App 应该发送 **原始 1bpp 位图数据**：
- 大小：400 × 300 像素
- 每行字节数：(400 + 7) / 8 = 50 字节
- 总大小：50 × 300 = 15,000 字节
- 无头部，直接像素数据

### 推荐改进方案

建议定义完整的错题推送协议：

```
[数据包格式]
┌─────────────────────────────────────────────────────────────┐
│ Magic (4B)     │ "IMS1"                                       │
├─────────────────────────────────────────────────────────────┤
│ Width (2B)     │ 400 (小端序)                                 │
├─────────────────────────────────────────────────────────────┤
│ Height (2B)    │ 300 (小端序)                                 │
├─────────────────────────────────────────────────────────────┤
│ Q_Size (4B)    │ 题目图片大小 (小端序)                         │
├─────────────────────────────────────────────────────────────┤
│ A_Size (4B)    │ 答案图片大小 (0=无答案) (小端序)             │
├─────────────────────────────────────────────────────────────┤
│ C_Len (2B)     │ 分类名称长度 (0=无分类) (小端序)            │
├─────────────────────────────────────────────────────────────┤
│ Flags (1B)     │ 标志位 (保留)                                │
├─────────────────────────────────────────────────────────────┤
│ Reserved (1B)  │ 保留                                          │
├─────────────────────────────────────────────────────────────┤
│ Timestamp (4B) │ Unix 时间戳 (小端序)                         │
├─────────────────────────────────────────────────────────────┤
│ Reserved (10B) │ 保留                                         │
├─────────────────────────────────────────────────────────────┤
│ Category       │ 分类名称 (UTF-8 字符串, 可变长度)            │
├─────────────────────────────────────────────────────────────┤
│ Question Image │ 题目 1bpp BMP 数据 (Q_Size 字节)             │
├─────────────────────────────────────────────────────────────┤
│ Answer Image   │ 答案 1bpp BMP 数据 (A_Size 字节, 可选)       │
└─────────────────────────────────────────────────────────────┘
```

**设备端接收代码位置**：`firmware/src/main.cpp` 的 `onMistakeReceived()`

---

## 文件结构

### 新增文件

| 文件 | 说明 |
|------|------|
| `firmware/src/ble.h` | BLE 模块头文件 |
| `firmware/src/ble.cpp` | BLE 实现 (Nordic UART, 多包重组) |
| `firmware/src/mistake.h` | 错题数据结构定义 |
| `firmware/src/mistake_storage.h` | 存储模块头文件 |
| `firmware/src/mistake_storage.cpp` | LittleFS 存储实现 |
| `firmware/src/mistake_mode.h` | 显示模式头文件 |
| `firmware/src/mistake_mode.cpp` | 显示模式实现 |

### 修改文件

| 文件 | 修改内容 |
|------|----------|
| `firmware/platformio.ini` | 添加 `mistake_book_wroom32e` 环境 |
| `firmware/src/config.h` | 添加 `MISTAKE_BUILD` 和按键定义 |
| `firmware/src/main.cpp` | 添加错题模式状态和 BLE 回调 |

---

## 编译和烧录

```bash
cd D:/workspace/code/inksight/firmware

# 编译
pio run

# 烧录到 COM5
pio run --target upload --upload-port COM5

# 查看串口输出
pio device monitor
```

---

## 待完成工作

### 高优先级

1. **标准化 BLE 协议**
   - 定义完整的错题数据包格式
   - 手机 App 按协议打包发送
   - 设备端解析并保存

2. **实现手机 App**
   - BLE 连接和通信
   - 渲染中文错题为 400×300 BMP
   - 按协议打包推送

3. **完善默认错题**
   - 添加真实的错题示例数据
   - 或者改为从网络获取

### 中优先级

4. **测试各种场景**
   - 多包重组边界测试
   - 大图片传输测试
   - 连接断开重连测试

5. **优化用户体验**
   - 添加按键音反馈
   - 添加 LED 状态指示
   - 优化刷新速度

### 低优先级

6. **实现 WiFi 后备方案**
   - BLE 推送失败时使用 WiFi
   - 从后端获取错题

7. **添加配置管理**
   - 通过 BLE 配置设备参数
   - 查看存储统计

---

## 技术参考

### BMP 数据格式

**当前使用**：原始 1bpp 位图（无头部）

**格式说明**：
- 每行 50 字节 (400 像素 / 8)
- 总共 300 行
- 位序：MSB first（最高位在前）
- 字节序：小端序

**方向处理**：
- 当前代码直接 memcpy，无翻转
- 如需调整，参考 mistake_mode.cpp 第 74-143 行的注释代码

### BLE MTU 限制

- 默认 MTU：~512 字节
- 大图片会自动分片
- 设备端 100ms 超时后重组
- 接收缓冲区：16KB

### LittleFS 限制

- 分区大小：~1.5MB
- 文件数量：建议 <100
- 单个文件大小：建议 <100KB

---

## 调试建议

### 串口监控

```bash
pio device monitor -b 115200
```

### 关键日志

**启动时**：
- `=== InkSight Mistake Book ===`
- `[STORAGE] Storage initialized`
- `[BLE] BLE initialized successfully`
- `[BLE] Advertising started`

**接收数据时**：
- `[BLE] Received XX bytes`
- `[BLE] Packet complete: XX bytes`
- `[MAIN] Received mistake data: XX bytes`

**按键操作时**：
- `[MISTAKE] Entered mistake mode`
- `[MISTAKE] Refreshed mistake X/Y`

### 常见问题

1. **BLE 连接失败**
   - 检查设备名是否为 "InkSight-Mistake"
   - 检查 UUID 是否匹配 Nordic UART

2. **图片不显示**
   - 检查图片大小是否为 15000 字节
   - 检查串口日志中的 size mismatch 错误

3. **显示异常**
   - 检查 BMP 数据格式是否正确
   - 参考 mistake_mode.cpp 的翻转代码

---

## 代码位置快速索引

| 功能 | 文件 | 函数/位置 |
|------|------|------------|
| BLE 初始化 | ble.cpp | `bleInit()` |
| BLE 接收回调 | ble.cpp | `CharacteristicCallbacks::onWrite()` |
| 数据重组 | ble.cpp | `bleLoop()` 超时检测 |
| 错题保存 | mistake_storage.cpp | `mistakeSave()` |
| 错题加载 | mistake_storage.cpp | `mistakeLoad()` |
| 索引解析 | mistake_storage.cpp | `loadIndex()` |
| 默认种子 | mistake_storage.cpp | `mistakeSeedDefaultsIfEmpty()` |
| 显示题目 | mistake_mode.cpp | `drawQuestionRegion()` |
| 显示答案 | mistake_mode.cpp | `drawAnswerRegion()` |
| 下一题 | mistake_mode.cpp | `mistakeModeNext()` |
| 上一题 | mistake_mode.cpp | `mistakeModePrev()` |
| 显示答案 | mistake_mode.cpp | `mistakeModeToggleAnswer()` |
| 掌握确认 | mistake_mode.cpp | `mistakeModeConfirm()` |
| 主接收回调 | main.cpp | `onMistakeReceived()` |

---

## 最后更新

**时间**：2025-01-22
**固件版本**：mistake_book_wroom32e
**状态**：基础功能完成，BLE 推送可用，图片显示方向已解决

**备注**：图片显示问题已由用户通过直接 memcpy 解决，原有的翻转代码已注释保留。
