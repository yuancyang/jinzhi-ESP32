#ifndef INKSIGHT_MISTAKE_STORAGE_H
#define INKSIGHT_MISTAKE_STORAGE_H

#include <Arduino.h>
#include "mistake.h"

// ── 文件路径 ───────────────────────────────────────────────────────────────────
#define MISTAKE_DIR         "/mistakes"
#define MISTAKE_INDEX_FILE  "/mistakes/index.json"
#define MISTAKE_DATA_PREFIX "/mistakes/item_"
#define MISTAKE_DATA_EXT    ".bin"

// ── 常量定义 ───────────────────────────────────────────────────────────────────
#define MAX_MISTAKE_COUNT   100     // 最大错题数量
#define INDEX_BUFFER_SIZE   2048    // 索引文件缓冲区大小

// ── 错题索引项（用于 index.json）──────────────────────────────────────────────────
struct MistakeIndexItem {
    int id;                 // 错题 ID
    String questionPreview; // 题目预览（前 30 字符）
    String category;        // 分类
    int difficulty;         // 难度
    int mastery;            // 掌握程度
    int reviewCount;        // 复习次数
    unsigned long createdAt;// 创建时间
    unsigned long lastReviewedAt; // 最后复习时间
};

// ── 错题索引 ─────────────────────────────────────────────────────────────────────
struct MistakeIndex {
    int total;              // 总数
    MistakeIndexItem items[MAX_MISTAKE_COUNT];
};

// ── 存储初始化 ───────────────────────────────────────────────────────────────────

// 初始化错题存储系统
// 创建必要的目录和文件
bool mistakeStorageInit();

// 检查存储系统是否已初始化
bool mistakeStorageReady();

// ── 错题 CRUD 操作 ────────────────────────────────────────────────────────────────

// 保存错题到存储
// 自动分配 ID 并更新索引
int mistakeSave(const MistakeItem &item);

// 读取错题
// 从存储中读取指定 ID 的错题
bool mistakeLoad(int id, MistakeItem &item);

// 读取指定索引的错题（0-based）
bool mistakeLoadByIndex(int index, MistakeItem &item);

// 删除错题
bool mistakeDelete(int id);

// 更新错题的掌握程度
bool mistakeUpdateMastery(int id, int mastery);

// 增加错题的复习次数
bool mistakeIncrementReviewCount(int id);

// ── 查询操作 ─────────────────────────────────────────────────────────────────────

// 获取错题总数
int mistakeGetCount();

// 获取错题索引
// 返回指向静态索引的指针，无需释放内存
const MistakeIndex* mistakeGetIndex();

// 按分类获取错题数量
int mistakeGetCountByCategory(const String &category);

// 按掌握程度获取错题列表
int mistakeGetByMastery(int mastery, int *outIds, int maxCount);

// 获取需要复习的错题（掌握程度 < 3）
int mistakeGetDueForReview(int *outIds, int maxCount);

// ── 存储管理 ───────────────────────────────────────────────────────────────────

// 清空所有错题
bool mistakeClearAll();

// 获取存储使用情况
// 返回已用字节数和总字节数
bool mistakeGetStorageUsage(size_t &used, size_t &total);

// 导出错题数据（用于备份）
// 返回 JSON 字符串，需要调用者释放
char* mistakeExportToJson();

// ── 调试 ─────────────────────────────────────────────────────────────────────────

// 打印索引信息（到串口）
void mistakePrintIndex();

// 打印存储统计信息
void mistakePrintStats();

// ── 默认错题种子 ─────────────────────────────────────────────────────────────

// 添加默认错题（仅在存储为空时调用）
// 返回 true 如果成功或已有数据，false 如果失败
bool mistakeSeedDefaultsIfEmpty();

#endif // INKSIGHT_MISTAKE_STORAGE_H
