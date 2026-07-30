# InkSight 错题本项目进度总结

## 项目概述

基于 InkSight 电子墨水屏项目，定制开发一个错题本设备。通过手机 App 蓝牙推送错题到设备，支持硬件按键操作浏览、显示答案、滚动等功能。

**硬件配置**：
- 芯片：ESP32-WROOM-32E
- 屏幕：中景园 4.2 英寸 SSD1683 黑白电子墨水屏 (400×300)
- USB 串口：CH343 (COM5)

---

## 已完成工作

### 1. 固件框架搭建

#### 1.1 PlatformIO 配置 (`firmware/platformio.ini`)
- 添加 `NimBLE-Arduino@^1.4.1` 蓝牙库依赖
- 创建 `mistake_book_wroom32e` 编译目标
- 设置默认环境为错题本模式

```ini
[env:mistake_book_wroom32e]
extends = common
board = esp32dev
upload_speed = 460800
build_flags =
    -DBOARD_PROFILE_ESP32_WROOM32E
    -DEPD_WIDTH=400
    -DEPD_HEIGHT=300
    -DEPD_PANEL_42_SSD1683_BW
    -DALLOW_INSECURE_FALLBACK=0
    -DMISTAKE_BUILD=1
    -DPIN_MISTAKE_NEXT=4
    -DPIN_MISTAKE_PREV=21
    -DPIN_MISTAKE_ANSWER=32
    -DPIN_MISTAKE_SCROLL=5
```

#### 1.2 按键定义 (`firmware/src/config.h`)
- 添加 `MISTAKE_BUILD` 编译开关
- 定义错题本专用按键：
  - `PIN_MISTAKE_NEXT = 4` - 下一题
  - `PIN_MISTAKE_PREV = 21` - 上一题
  - `PIN_MISTAKE_ANSWER = 32` - 显示答案
  - `PIN_MISTAKE_SCROLL = 5` - 滚动
- 定义按键时序常量

### 2. 蓝牙模块 (`firmware/src/ble.cpp/h`)

**已完成功能**：
- BLE 设备初始化（设备名："InkSight-Mistake"）
- Nordic UART Service 实现（标准 UUID）
- TX/RX 特征值配置
- 连接/断开回调处理
- 数据接收回调接口（未注册）
- 发送/通知功能
- 配对信息清除

**已知问题**：
- `bleSetMistakeCallback()` 接口已定义但未被调用
- 无多包重组机制
- 无协议解析器
- 接收后仅回复 "OK"，未调用 `mistakeSave()`

### 3. 错题存储 (`firmware/src/mistake_storage.cpp/h`)

**已完成功能**：
- LittleFS 文件系统初始化
- 目录结构：`/mistakes/index.json` + `/mistakes/item_*.bin`
- 索引文件保存/加载
- 错题保存、加载、删除
- 掌握程度更新
- 复习次数统计
- 分类统计
- 存储使用情况查询

**已知问题**：
- `loadIndex()` 只读取 `total` 字段，不重构 `items[]`
- 重启后 `gNextId` 计算可能基于未初始化数据
- `mistakeExportToJson()` 未实现
- JSON 输出未转义特殊字符
- 默认题目种子函数未实现

### 4. 错题显示模式 (`firmware/src/mistake_mode.cpp/h`)

**已完成功能**：
- 模式初始化/进入/退出
- 题目/答案区域布局定义
- 状态栏显示（分类、进度）
- 翻页导航（下一题/上一题）
- 答案显示切换
- 滚动偏移管理
- 按键检测（短按/长按）

**已知问题**：
- `drawQuestionRegion()` 遍历字符但不绘制（第 116 行注释显示问题）
- `drawAnswerRegion()` 同样只遍历不绘制（第 158 行）
- `drawSeparator()` 的 `byteY = y / 8` 计算错误，应直接用行号
- `mistakeModeConfirm()` 使用 `timestamp` 作为 ID（第 339 行）
- UTF-8 按字节处理，无法显示中文
- 换行处理不完整

### 5. 主程序集成 (`firmware/src/main.cpp`)

**已完成修改**：
- 添加 `DeviceState::MISTAKE_MODE` 状态
- 错题模式下跳过 WiFi 连接（保留编译）
- 启动时初始化 LittleFS、BLE、错题模式
- 配置四个物理按键
- 根据错题数量显示首屏或 BLE 等待页

**启动界面**（ASCII，因无中文字体）：
```
MISTAKE BOOK
BLE READY
SCAN DEVICE:
InkSight-Mistake
```

### 6. 编译和烧录

**编译结果**（成功）：
```
mistake_book_wroom32e SUCCESS
RAM: 102,564 / 327,680 bytes (31.3%)
Flash: 1,411,245 / 1,966,080 bytes (71.8%)
```

**烧录结果**（成功）：
- 端口：COM5 (CH343)
- 芯片：ESP32-D0WD-V3 revision 3.1
- MAC: 28:05:a5:5f:cd:c8
- 所有区域通过哈希验证

**屏幕显示验证**：用户确认看到 BLE 等待页

---

## 待完成工作

### 高优先级（核心功能）

#### 1. 中文字体支持 🔴
**当前状态**：仅支持 5×7 ASCII 字符

**需要实现**：
- [ ] 创建 16×16 中文字体数据文件
- [ ] 实现 UTF-8 解码器
- [ ] 扩展 `getGlyph()` 支持中文查找
- [ ] 实现 `drawChineseChar()` 函数
- [ ] 混合 ASCII/中文渲染

**建议字符集**（约 100-200 字）：
- 数字：一、二、三、四、五、六、七、八、九、十、百、千、万、零
- 数学：＋、－、×、÷、＝、＜、＞、≈、°
- 常用字：是、的、了、在、有、和、与、或、非
- 学科：数、学、语、英、物、化、生、史、地、政
- 疑问：什、么、哪、怎、谁、几、多、少

#### 2. 文本渲染修复 🔴
**当前状态**：`drawQuestionRegion()` 和 `drawAnswerRegion()` 不绘制内容

**需要修复**：
- [ ] 实现逐字符渲染（调用绘制函数）
- [ ] 修正 `drawSeparator()` 的行地址计算
- [ ] 实现自动换行
- [ ] 修复 `mistakeModeConfirm()` 的 ID 使用

#### 3. 默认题目种子 🔴
**需要实现**：
```cpp
bool mistakeSeedDefaultsIfEmpty()
```
**功能**：
- [ ] 检查存储是否为空
- [ ] 幂等性：只在首次创建时添加
- [ ] 添加 3-5 道中文示例题目
- [ ] 包含：数学、英语、常识等分类

#### 4. 索引持久化修复 🔴
**需要修复**：
- [ ] `loadIndex()` 重构 `items[]` 数组
- [ ] 正确计算 `gNextId`
- [ ] 验证重启后数据一致性

### 中优先级（完善功能）

#### 5. BLE 协议完整实现
**需要实现**：
- [ ] 注册 `bleSetMistakeCallback()` 到 main
- [ ] 实现多包重组（支持大数据）
- [ ] 解析 `MistakeHeader` 结构
- [ ] 调用 `mistakeSave()` 保存
- [ ] 收到错题后自动刷新显示

#### 6. 错题数据结构修正
**需要修复**：
- [ ] `MISTAKE_MAGIC` 是 5 字节但 `char magic[4]` 只能存 4 字节
- [ ] 统一 header 大小和注释
- [ ] 考虑使用文本协议替代二进制（更稳定）

#### 7. 长文本滚动
**需要完善**：
- [ ] 准确计算总行数（当前粗略估计）
- [ ] 页面导航（Page Up/Down）
- [ ] 滚动位置持久化

### 低优先级（优化）

#### 8. 性能优化
- [ ] 局部刷新优化（减少闪烁）
- [ ] 字体缓存（加速中文查找）
- [ ] 显示缓冲区管理

#### 9. 用户体验
- [ ] 键盘防抖优化
- [ ] 滚动平滑处理
- [ ] 电池电量显示

#### 10. 配对管理
- [ ] 实现白名单机制
- [ ] 配对信息持久化
- [ ] 自动重连

---

## 技术约束

### Flash/RAM 使用
- 当前：RAM 31.3%, Flash 71.8%
- 剩余空间有限，中文字体需精简

### 屏幕特性
- 400×300 单色位图
- 刷新慢（全刷约 2-3 秒）
- 局部刷新有残留风险

### 按键限制
- GPIO5 是启动引导引脚，上电时不能错误拉低
- 四个物理按键，无编码器

---

## 文件清单

### 新增文件
| 文件 | 行数 | 状态 |
|------|------|------|
| `firmware/src/ble.h` | ~50 | ✅ 完成 |
| `firmware/src/ble.cpp` | ~240 | ⚠️ 部分完成 |
| `firmware/src/mistake.h` | ~115 | ⚠️ 有缺陷 |
| `firmware/src/mistake_storage.h` | ~105 | ✅ 完成 |
| `firmware/src/mistake_storage.cpp` | ~500 | ⚠️ 有缺陷 |
| `firmware/src/mistake_mode.h` | ~50 | ✅ 完成 |
| `firmware/src/mistake_mode.cpp` | ~525 | ⚠️ 有缺陷 |

### 修改文件
| 文件 | 修改内容 |
|------|----------|
| `firmware/platformio.ini` | 添加 BLE 库、mistake 环境 |
| `firmware/src/config.h` | 添加 MISTAKE_BUILD 和按键定义 |
| `firmware/src/main.cpp` | 添加错题模式状态和初始化 |

---

## 下一步计划

### 立即执行（按顺序）
1. **创建中文字体数据文件**
   - 16×16 点阵，约 100 常用字
   - 存储在 `firmware/src/chinese_font.h`

2. **实现 UTF-8 解码和渲染**
   - `utf8NextChar()` 函数
   - `drawChineseChar()` 函数
   - 扩展 `drawText()` 支持混合

3. **修复文本渲染**
   - 修正 `drawQuestionRegion()` 和 `drawAnswerRegion()`
   - 修正 `drawSeparator()`
   - 实现自动换行

4. **添加默认题目**
   - 实现 `mistakeSeedDefaultsIfEmpty()`
   - 在启动时调用

5. **修复索引持久化**
   - 完善 `loadIndex()`
   - 测试重启数据一致性

### 后续工作
6. 完善 BLE 协议和回调
7. 实现多包重组
8. 优化滚动和翻页体验
9. 添加配置管理（手机 App 配对）

---

## 备注

- 用户手动下载了 ESP32 2.0.17 框架并配置到 PlatformIO
- GPIO5 作为滚动按键，需注意上电时序
- 当前编译工具链：Xtensa 32.0.1
- 中文参考实现可参考 `display.cpp` 中的 `drawGlyph16()` 函数（用于时间显示）

---

**最后更新**：2025-01-22
**固件版本**：mistake_book_wroom32e
**状态**：基础框架完成，核心功能待实现
