#ifndef INKSIGHT_MISTAKE_H
#define INKSIGHT_MISTAKE_H

#include <Arduino.h>

// ── 错题协议 Magic Number ───────────────────────────────────────────────────────
#define MISTAKE_MAGIC      "IMS1"  // InkSight Mistake v1 (4 bytes)
#define MISTAKE_MAGIC_LEN  4

// ── 错题二进制协议头部（32 字节）────────────────────────────────────────────────
// 手机 App 渲染 BMP 后通过 BLE 推送到设备
struct MistakeHeader {
    char magic[4];        // Magic: "IMS1"
    uint16_t w;           // 题目图片宽度（小端序）
    uint16_t h;           // 题目图片高度（小端序）
    uint32_t q_size;      // 题目 BMP 数据大小（小端序）
    uint32_t a_size;      // 答案 BMP 数据大小（小端序，0 表示无答案）
    uint16_t c_len;       // 分类名称长度（小端序，可选）
    uint8_t  difficulty;  // 难度 1=简单, 2=中等, 3=困难
    uint8_t  flags;       // 标志位（保留）
    uint32_t timestamp;   // Unix 时间戳（小端序）
    uint8_t  reserved[10]; // 保留字段
};

// 标志位定义（保留供未来使用）
#define MISTAKE_FLAG_HAS_ANSWER   0x01  // 有答案图片
#define MISTAKE_FLAG_HAS_CATEGORY 0x02  // 有分类信息

// ── 错题项目 ─────────────────────────────────────────────────────────────────────
// 专注于 BMP 图片存储，文本渲染由手机 App 完成
struct MistakeItem {
    MistakeHeader header;
    String category;      // 分类名称（如：数学、英语等）
    uint8_t *q_image;     // 题目 BMP 图片数据
    uint8_t *a_image;     // 答案 BMP 图片数据（可选）
    size_t q_image_len;   // 题目图片数据长度
    size_t a_image_len;   // 答案图片数据长度
    int index;            // 在列表中的索引
    bool reviewed;        // 是否已复习
    int mastery;          // 掌握程度 0=未标记, 1=不会, 2=模糊, 3=掌握
    uint32_t id;          // 错题唯一 ID
};

// ── 协议解析辅助函数 ───────────────────────────────────────────────────────────

// 读取小端序 16 位整数
inline uint16_t readLe16(const uint8_t *buf) {
    return buf[0] | ((uint16_t)buf[1] << 8);
}

// 读取小端序 32 位整数
inline uint32_t readLe32(const uint8_t *buf) {
    return buf[0] | ((uint32_t)buf[1] << 8) | ((uint32_t)buf[2] << 16) | ((uint32_t)buf[3] << 24);
}

// 写入小端序 16 位整数
inline void writeLe16(uint8_t *buf, uint16_t value) {
    buf[0] = value & 0xFF;
    buf[1] = (value >> 8) & 0xFF;
}

// 写入小端序 32 位整数
inline void writeLe32(uint8_t *buf, uint32_t value) {
    buf[0] = value & 0xFF;
    buf[1] = (value >> 8) & 0xFF;
    buf[2] = (value >> 16) & 0xFF;
    buf[3] = (value >> 24) & 0xFF;
}

// ── 协议验证 ───────────────────────────────────────────────────────────────────

// 验证 Mistake 头部 Magic
inline bool isValidMistakeHeader(const uint8_t *header) {
    return memcmp(header, MISTAKE_MAGIC, MISTAKE_MAGIC_LEN) == 0;
}

// 计算完整错题数据包的总长度
inline size_t calculateMistakePacketLen(const MistakeHeader &hdr) {
    size_t len = sizeof(MistakeHeader);
    len += hdr.c_len;  // 分类名称长度
    len += hdr.q_size; // 题目图片大小
    len += hdr.a_size; // 答案图片大小
    return len;
}

// ── 错题显示模式 ───────────────────────────────────────────────────────────────

enum class MistakeDisplayMode : uint8_t {
    QUESTION,      // 仅显示题目
    ANSWER,        // 显示题目 + 答案
    SCROLL_Q,      // 滚动查看长题目
    SCROLL_A,      // 滚动查看长答案
};

// ── 错题本模式状态 ─────────────────────────────────────────────────────────────

struct MistakeModeState {
    bool active;               // 是否处于错题本模式
    int currentIndex;          // 当前显示的错题索引
    int totalCount;            // 错题总数
    MistakeDisplayMode displayMode;  // 当前显示模式
    bool showAnswer;           // 是否显示答案
    int scrollOffset;          // 滚动偏移量（像素）
    int rating;                // 当前评分（0=未评分, 1=不会, 2=模糊, 3=掌握）
    unsigned long lastRefreshAt;  // 上次刷新时间
};

#endif // INKSIGHT_MISTAKE_H
