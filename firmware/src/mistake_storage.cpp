// InkSight Mistake Book - Storage Module
// 错题存储模块，使用 LittleFS 管理错题数据

#include "mistake_storage.h"
#include <LittleFS.h>
#include "config.h"

// ── 全局变量 ───────────────────────────────────────────────────────────────

static bool storageReady = false;
static MistakeIndex gIndex;      // 全局索引缓存
static int gNextId = 1;          // 下一个可用的 ID

// ── JSON 解析辅助函数（参考 network.cpp 的轻量级实现）──────────────────────────

// 提取字符串字段
static String extractJsonString(const String &json, const char *key) {
    String needle = String("\"") + key + "\"";
    int start = json.indexOf(needle);
    if (start < 0) return "";

    // 跳过冒号
    int colon = json.indexOf(':', start);
    if (colon < 0) return "";

    // 跳过空格
    int valStart = colon + 1;
    while (valStart < json.length() && (json[valStart] == ' ' || json[valStart] == '\t')) {
        valStart++;
    }

    // 检查是否是字符串
    if (valStart >= json.length() || json[valStart] != '"') return "";

    valStart++; // 跳过开始引号
    int valEnd = json.indexOf('"', valStart);
    if (valEnd < 0) return "";

    return json.substring(valStart, valEnd);
}

// 提取整数字段
static int extractJsonInt(const String &json, const char *key, int defaultValue) {
    String needle = String("\"") + key + "\"";
    int start = json.indexOf(needle);
    if (start < 0) return defaultValue;

    int colon = json.indexOf(':', start);
    if (colon < 0) return defaultValue;

    int valStart = colon + 1;
    while (valStart < json.length() && (json[valStart] == ' ' || json[valStart] == '\t')) {
        valStart++;
    }

    // 读取数字
    int valEnd = valStart;
    while (valEnd < json.length() && (isdigit(json[valEnd]) || json[valEnd] == '-')) {
        valEnd++;
    }

    if (valEnd == valStart) return defaultValue;
    return json.substring(valStart, valEnd).toInt();
}

// 提取长整数字段
static unsigned long extractJsonULong(const String &json, const char *key, unsigned long defaultValue) {
    String needle = String("\"") + key + "\"";
    int start = json.indexOf(needle);
    if (start < 0) return defaultValue;

    int colon = json.indexOf(':', start);
    if (colon < 0) return defaultValue;

    int valStart = colon + 1;
    while (valStart < json.length() && (json[valStart] == ' ' || json[valStart] == '\t')) {
        valStart++;
    }

    int valEnd = valStart;
    while (valEnd < json.length() && isdigit(json[valEnd])) {
        valEnd++;
    }

    if (valEnd == valStart) return defaultValue;
    return json.substring(valStart, valEnd).toInt();
}

// ── 索引文件操作 ───────────────────────────────────────────────────────────────

// 保存索引到文件
static bool saveIndex() {
    File file = LittleFS.open(MISTAKE_INDEX_FILE, "w");
    if (!file) {
        Serial.println("[STORAGE] Failed to open index file for writing");
        return false;
    }

    // 构建 JSON
    String json = "{\n  \"total\": " + String(gIndex.total) + ",\n  \"items\": [\n";

    for (int i = 0; i < gIndex.total; i++) {
        const MistakeIndexItem &item = gIndex.items[i];
        json += "    {\n";
        json += "      \"id\": " + String(item.id) + ",\n";
        json += "      \"question\": \"" + item.questionPreview + "\",\n";
        json += "      \"category\": \"" + item.category + "\",\n";
        json += "      \"difficulty\": " + String(item.difficulty) + ",\n";
        json += "      \"mastery\": " + String(item.mastery) + ",\n";
        json += "      \"reviewCount\": " + String(item.reviewCount) + ",\n";
        json += "      \"createdAt\": " + String(item.createdAt) + ",\n";
        json += "      \"lastReviewedAt\": " + String(item.lastReviewedAt) + "\n";
        json += "    }";
        if (i < gIndex.total - 1) json += ",";
        json += "\n";
    }

    json += "  ]\n}";

    file.print(json);
    file.close();

    Serial.println("[STORAGE] Index saved");
    return true;
}

// 从文件加载索引
static bool loadIndex() {
    File file = LittleFS.open(MISTAKE_INDEX_FILE, "r");
    if (!file) {
        Serial.println("[STORAGE] No index file found, creating new");
        gIndex.total = 0;
        return saveIndex();
    }

    String json = file.readString();
    file.close();

    // 解析 JSON
    gIndex.total = extractJsonInt(json, "total", 0);

    // 解析 items 数组
    // 简化实现：通过搜索 "items": [ 后的每个对象来解析
    int itemsStart = json.indexOf("\"items\":");
    if (itemsStart < 0) {
        Serial.println("[STORAGE] No items array in index");
        gIndex.total = 0;
        return saveIndex();
    }

    // 跳到数组开始
    int arrayStart = json.indexOf("[", itemsStart);
    if (arrayStart < 0) {
        Serial.println("[STORAGE] Invalid items array format");
        gIndex.total = 0;
        return false;
    }

    // 解析每个 item（简化版：只解析必要的字段）
    int itemIdx = 0;
    int searchPos = arrayStart + 1;

    // 限制解析数量
    int maxItems = min(gIndex.total, MAX_MISTAKE_COUNT);

    while (itemIdx < maxItems && searchPos < json.length()) {
        // 查找下一个对象的开始 "{"
        int objStart = json.indexOf("{", searchPos);
        if (objStart < 0 || objStart > json.indexOf("]", searchPos)) break;

        // 查找对象的结束 "}"
        int objEnd = json.indexOf("}", objStart);
        if (objEnd < 0) break;

        // 提取对象的 JSON 字符串
        String objJson = json.substring(objStart, objEnd + 1);

        // 解析字段
        int id = extractJsonInt(objJson, "id", 0);
        String question = extractJsonString(objJson, "question");
        String category = extractJsonString(objJson, "category");
        int difficulty = extractJsonInt(objJson, "difficulty", 1);
        int mastery = extractJsonInt(objJson, "mastery", 0);
        int reviewCount = extractJsonInt(objJson, "reviewCount", 0);
        unsigned long createdAt = extractJsonULong(objJson, "createdAt", 0);
        unsigned long lastReviewedAt = extractJsonULong(objJson, "lastReviewedAt", 0);

        // 填充索引项
        gIndex.items[itemIdx].id = id;
        gIndex.items[itemIdx].questionPreview = question;
        gIndex.items[itemIdx].category = category;
        gIndex.items[itemIdx].difficulty = difficulty;
        gIndex.items[itemIdx].mastery = mastery;
        gIndex.items[itemIdx].reviewCount = reviewCount;
        gIndex.items[itemIdx].createdAt = createdAt;
        gIndex.items[itemIdx].lastReviewedAt = lastReviewedAt;

        itemIdx++;
        searchPos = objEnd + 1;
    }

    // 更新实际解析的数量
    gIndex.total = itemIdx;

    Serial.printf("[STORAGE] Index loaded: %d items\n", gIndex.total);
    return true;
}

// ── 初始化 ─────────────────────────────────────────────────────────────────────

bool mistakeStorageInit() {
    if (storageReady) {
        return true;
    }

    Serial.println("[STORAGE] Initializing mistake storage...");

    if (!LittleFS.begin(true)) {  // true = format if failed
        Serial.println("[STORAGE] LittleFS mount failed");
        return false;
    }

    // 创建目录
    if (!LittleFS.exists(MISTAKE_DIR)) {
        LittleFS.mkdir(MISTAKE_DIR);
        Serial.println("[STORAGE] Created mistakes directory");
    }

    // 加载或创建索引
    if (!loadIndex()) {
        return false;
    }

    // 计算下一个 ID
    if (gIndex.total > 0) {
        gNextId = gIndex.items[gIndex.total - 1].id + 1;
    }

    storageReady = true;
    Serial.println("[STORAGE] Storage initialized");
    return true;
}

bool mistakeStorageReady() {
    return storageReady;
}

// ── CRUD 操作 ─────────────────────────────────────────────────────────────────

int mistakeSave(const MistakeItem &item) {
    if (!storageReady) {
        Serial.println("[STORAGE] Storage not ready");
        return -1;
    }

    if (gIndex.total >= MAX_MISTAKE_COUNT) {
        Serial.println("[STORAGE] Max mistake count reached");
        return -1;
    }

    int id = item.id > 0 ? item.id : gNextId++;
    String filename = String(MISTAKE_DATA_PREFIX) + id + MISTAKE_DATA_EXT;

    // 打开文件写入
    File file = LittleFS.open(filename, "w");
    if (!file) {
        Serial.println("[STORAGE] Failed to create data file");
        return -1;
    }

    // 写入头部
    file.write((const uint8_t*)&item.header, sizeof(MistakeHeader));

    // 写入分类名称（如果有）
    if (item.header.c_len > 0 && item.category.length() > 0) {
        file.write((const uint8_t*)item.category.c_str(), item.header.c_len);
    }

    // 写入题目 BMP 图片
    if (item.q_image && item.q_image_len > 0) {
        file.write(item.q_image, item.q_image_len);
    }

    // 写入答案 BMP 图片（如果有）
    if (item.a_image && item.a_image_len > 0) {
        file.write(item.a_image, item.a_image_len);
    }

    file.close();

    // 更新索引
    int idx = gIndex.total;
    gIndex.items[idx].id = id;
    gIndex.items[idx].questionPreview = "[BMP Image]";
    gIndex.items[idx].category = item.category;
    gIndex.items[idx].difficulty = item.header.difficulty;
    gIndex.items[idx].mastery = 0;
    gIndex.items[idx].reviewCount = 0;
    gIndex.items[idx].createdAt = item.header.timestamp;
    gIndex.items[idx].lastReviewedAt = 0;
    gIndex.total++;

    saveIndex();

    Serial.printf("[STORAGE] Saved mistake with ID: %d\n", id);
    return id;
}

bool mistakeLoad(int id, MistakeItem &item) {
    if (!storageReady) return false;

    String filename = String(MISTAKE_DATA_PREFIX) + id + MISTAKE_DATA_EXT;
    File file = LittleFS.open(filename, "r");
    if (!file) {
        Serial.printf("[STORAGE] Failed to open mistake %d\n", id);
        return false;
    }

    const size_t fileSize = file.size();
    if (fileSize < sizeof(MistakeHeader)) {
        Serial.printf("[STORAGE] Mistake %d is truncated (%d bytes)\n",
                      id, fileSize);
        file.close();
        return false;
    }

    // 读取头部
    if (file.read((uint8_t*)&item.header, sizeof(MistakeHeader)) !=
        sizeof(MistakeHeader)) {
        file.close();
        return false;
    }

    const size_t expectedSize = sizeof(MistakeHeader) +
                                item.header.c_len +
                                item.header.q_size +
                                item.header.a_size;
    if (memcmp(item.header.magic, MISTAKE_MAGIC, MISTAKE_MAGIC_LEN) != 0 ||
        item.header.w != W || item.header.h != H ||
        item.header.q_size != IMG_BUF_LEN || fileSize != expectedSize) {
        Serial.printf("[STORAGE] Mistake %d is invalid: file=%d expected=%d\n",
                      id, fileSize, expectedSize);
        file.close();
        return false;
    }

    // 读取分类名称（如果有）
    item.category = "";
    if (item.header.c_len > 0) {
        char *cBuf = new char[item.header.c_len + 1];
        file.read((uint8_t*)cBuf, item.header.c_len);
        cBuf[item.header.c_len] = '\0';
        item.category = String(cBuf);
        delete[] cBuf;
    }

    // 读取题目 BMP 图片
    item.q_image_len = item.header.q_size;
    item.q_image = nullptr;
    if (item.q_image_len > 0) {
        item.q_image = new uint8_t[item.q_image_len];
        file.read(item.q_image, item.q_image_len);
    }

    // 读取答案 BMP 图片（如果有）
    item.a_image_len = item.header.a_size;
    item.a_image = nullptr;
    if (item.a_image_len > 0) {
        item.a_image = new uint8_t[item.a_image_len];
        file.read(item.a_image, item.a_image_len);
    }

    file.close();

    // 设置 ID
    item.id = id;

    // 查找索引以获取额外信息
    for (int i = 0; i < gIndex.total; i++) {
        if (gIndex.items[i].id == id) {
            item.index = i;
            item.reviewed = (gIndex.items[i].reviewCount > 0);
            item.mastery = gIndex.items[i].mastery;
            break;
        }
    }

    Serial.printf("[STORAGE] Loaded mistake ID: %d (Q:%d bytes, A:%d bytes)\n",
                 id, item.q_image_len, item.a_image_len);
    return true;
}

bool mistakeLoadByIndex(int index, MistakeItem &item) {
    if (index < 0 || index >= gIndex.total) {
        return false;
    }

    return mistakeLoad(gIndex.items[index].id, item);
}

bool mistakeDelete(int id) {
    if (!storageReady) return false;

    String filename = String(MISTAKE_DATA_PREFIX) + id + MISTAKE_DATA_EXT;
    if (!LittleFS.remove(filename)) {
        Serial.printf("[STORAGE] Failed to delete mistake %d\n", id);
        return false;
    }

    // 从索引中移除
    for (int i = 0; i < gIndex.total; i++) {
        if (gIndex.items[i].id == id) {
            // 后续元素前移
            for (int j = i; j < gIndex.total - 1; j++) {
                gIndex.items[j] = gIndex.items[j + 1];
            }
            gIndex.total--;
            break;
        }
    }

    saveIndex();
    Serial.printf("[STORAGE] Deleted mistake ID: %d\n", id);
    return true;
}

bool mistakeUpdateMastery(int id, int mastery) {
    if (!storageReady) return false;

    for (int i = 0; i < gIndex.total; i++) {
        if (gIndex.items[i].id == id) {
            gIndex.items[i].mastery = mastery;
            saveIndex();
            Serial.printf("[STORAGE] Updated mastery for ID %d: %d\n", id, mastery);
            return true;
        }
    }

    return false;
}

bool mistakeIncrementReviewCount(int id) {
    if (!storageReady) return false;

    for (int i = 0; i < gIndex.total; i++) {
        if (gIndex.items[i].id == id) {
            gIndex.items[i].reviewCount++;
            gIndex.items[i].lastReviewedAt = millis() / 1000UL;
            saveIndex();
            return true;
        }
    }

    return false;
}

// ── 查询操作 ─────────────────────────────────────────────────────────────────

int mistakeGetCount() {
    return gIndex.total;
}

const MistakeIndex* mistakeGetIndex() {
    return &gIndex;
}

int mistakeGetCountByCategory(const String &category) {
    int count = 0;
    for (int i = 0; i < gIndex.total; i++) {
        if (gIndex.items[i].category == category) {
            count++;
        }
    }
    return count;
}

int mistakeGetByMastery(int mastery, int *outIds, int maxCount) {
    int count = 0;
    for (int i = 0; i < gIndex.total && count < maxCount; i++) {
        if (gIndex.items[i].mastery == mastery) {
            outIds[count++] = gIndex.items[i].id;
        }
    }
    return count;
}

int mistakeGetDueForReview(int *outIds, int maxCount) {
    int count = 0;
    for (int i = 0; i < gIndex.total && count < maxCount; i++) {
        if (gIndex.items[i].mastery < 3) {  // 未完全掌握
            outIds[count++] = gIndex.items[i].id;
        }
    }
    return count;
}

// ── 存储管理 ─────────────────────────────────────────────────────────────────

bool mistakeClearAll() {
    if (!storageReady) return false;

    // 删除所有 .bin 文件
    File root = LittleFS.open(MISTAKE_DIR);
    File file = root.openNextFile();
    while (file) {
        String name = file.name();
        if (name.endsWith(MISTAKE_DATA_EXT)) {
            LittleFS.remove(name);
        }
        file = root.openNextFile();
    }

    // 重置索引
    gIndex.total = 0;
    gNextId = 1;
    saveIndex();

    Serial.println("[STORAGE] All mistakes cleared");
    return true;
}

bool mistakeGetStorageUsage(size_t &used, size_t &total) {
    if (!storageReady) return false;

    used = 0;
    total = LittleFS.totalBytes();

    // 计算所有文件大小
    File root = LittleFS.open(MISTAKE_DIR);
    File file = root.openNextFile();
    while (file) {
        used += file.size();
        file = root.openNextFile();
    }

    return true;
}

// ── 调试 ─────────────────────────────────────────────────────────────────────

void mistakePrintIndex() {
    Serial.printf("[STORAGE] Index (%d items):\n", gIndex.total);
    for (int i = 0; i < gIndex.total; i++) {
        const MistakeIndexItem &item = gIndex.items[i];
        Serial.printf("  [%d] ID=%d %s: %s...\n", i, item.id,
                     item.category.c_str(), item.questionPreview.c_str());
    }
}

void mistakePrintStats() {
    size_t used, total;
    if (mistakeGetStorageUsage(used, total)) {
        Serial.printf("[STORAGE] Usage: %zu / %zu bytes (%.1f%%)\n",
                     used, total, (float)used * 100 / total);
    }

    // 按分类统计
    Serial.println("[STORAGE] By category:");
    // 简化实现，实际可以更详细

    // 按掌握程度统计
    int masteryCounts[4] = {0};
    for (int i = 0; i < gIndex.total; i++) {
        int m = gIndex.items[i].mastery;
        if (m >= 0 && m <= 3) masteryCounts[m]++;
    }
    Serial.printf("  Unrated: %d\n", masteryCounts[0]);
    Serial.printf("  Don't know: %d\n", masteryCounts[1]);
    Serial.printf("  Fuzzy: %d\n", masteryCounts[2]);
    Serial.printf("  Mastered: %d\n", masteryCounts[3]);
}

// ── 默认错题种子 ─────────────────────────────────────────────────────────────

// 创建题目图片数据
static void createMistakeImage(uint8_t *buffer, const char *text, bool isQuestion) {
    int rowBytes = (W + 7) / 8;
    memset(buffer, 0xFF, rowBytes * H);  // 白色背景

    // 暂时只显示白色背景，避免 drawText 可能的除零错误
    // TODO: 等修复 drawText 后再添加文本渲染
}

// 添加默认错题（仅在存储为空时调用）
bool mistakeSeedDefaultsIfEmpty() {
    if (!storageReady) {
        Serial.println("[STORAGE] Storage not ready for seeding");
        return false;
    }

    if (gIndex.total > 0) {
        Serial.printf("[STORAGE] Already has %d mistakes, skipping seed\n", gIndex.total);
        return true;
    }

    Serial.println("[STORAGE] Seeding default mistakes...");

    int rowBytes = (W + 7) / 8;
    size_t imgSize = rowBytes * H;
    extern uint8_t imgBuf[];

    // ===== 题目 1: 数学题 =====
    MistakeItem item1;
    memset(&item1, 0, sizeof(item1));
    item1.id = 1;
    item1.header.magic[0] = 'I'; item1.header.magic[1] = 'M'; item1.header.magic[2] = 'S'; item1.header.magic[3] = '1';
    item1.header.w = W;
    item1.header.h = H;
    item1.header.q_size = imgSize;
    item1.header.a_size = imgSize;
    item1.header.c_len = 7;
    item1.header.difficulty = 1;
    item1.header.flags = 0;
    item1.header.timestamp = millis() / 1000;
    item1.category = "Math";

    item1.q_image = new uint8_t[imgSize];
    item1.q_image_len = imgSize;
    createMistakeImage(item1.q_image, "What is 15 + 27?", true);

    item1.a_image = new uint8_t[imgSize];
    item1.a_image_len = imgSize;
    createMistakeImage(item1.a_image, "Answer: 42", false);

    int id1 = mistakeSave(item1);
    delete[] item1.q_image;
    delete[] item1.a_image;

    // ===== 题目 2: 英语题 =====
    MistakeItem item2;
    memset(&item2, 0, sizeof(item2));
    item2.id = 2;
    item2.header.magic[0] = 'I'; item2.header.magic[1] = 'M'; item2.header.magic[2] = 'S'; item2.header.magic[3] = '1';
    item2.header.w = W;
    item2.header.h = H;
    item2.header.q_size = imgSize;
    item2.header.a_size = imgSize;
    item2.header.c_len = 7;
    item2.header.difficulty = 2;
    item2.header.flags = 0;
    item2.header.timestamp = millis() / 1000;
    item2.category = "English";

    item2.q_image = new uint8_t[imgSize];
    item2.q_image_len = imgSize;
    createMistakeImage(item2.q_image, "Choose correct form", true);

    item2.a_image = new uint8_t[imgSize];
    item2.a_image_len = imgSize;
    createMistakeImage(item2.a_image, "Answer: does", false);

    int id2 = mistakeSave(item2);
    delete[] item2.q_image;
    delete[] item2.a_image;

    // ===== 题目 3: 科学题 =====
    MistakeItem item3;
    memset(&item3, 0, sizeof(item3));
    item3.id = 3;
    item3.header.magic[0] = 'I'; item3.header.magic[1] = 'M'; item3.header.magic[2] = 'S'; item3.header.magic[3] = '1';
    item3.header.w = W;
    item3.header.h = H;
    item3.header.q_size = imgSize;
    item3.header.a_size = imgSize;
    item3.header.c_len = 7;
    item3.header.difficulty = 1;
    item3.header.flags = 0;
    item3.header.timestamp = millis() / 1000;
    item3.category = "Science";

    item3.q_image = new uint8_t[imgSize];
    item3.q_image_len = imgSize;
    createMistakeImage(item3.q_image, "What is H2O?", true);

    item3.a_image = new uint8_t[imgSize];
    item3.a_image_len = imgSize;
    createMistakeImage(item3.a_image, "Answer: Water", false);

    int id3 = mistakeSave(item3);
    delete[] item3.q_image;
    delete[] item3.a_image;

    // ===== 题目 4: 地理题 =====
    MistakeItem item4;
    memset(&item4, 0, sizeof(item4));
    item4.id = 4;
    item4.header.magic[0] = 'I'; item4.header.magic[1] = 'M'; item4.header.magic[2] = 'S'; item4.header.magic[3] = '1';
    item4.header.w = W;
    item4.header.h = H;
    item4.header.q_size = imgSize;
    item4.header.a_size = imgSize;
    item4.header.c_len = 7;
    item4.header.difficulty = 2;
    item4.header.flags = 0;
    item4.header.timestamp = millis() / 1000;
    item4.category = "Geography";

    item4.q_image = new uint8_t[imgSize];
    item4.q_image_len = imgSize;
    createMistakeImage(item4.q_image, "Capital of France?", true);

    item4.a_image = new uint8_t[imgSize];
    item4.a_image_len = imgSize;
    createMistakeImage(item4.a_image, "Answer: Paris", false);

    int id4 = mistakeSave(item4);
    delete[] item4.q_image;
    delete[] item4.a_image;

    // ===== 题目 5: 数学题2 =====
    MistakeItem item5;
    memset(&item5, 0, sizeof(item5));
    item5.id = 5;
    item5.header.magic[0] = 'I'; item5.header.magic[1] = 'M'; item5.header.magic[2] = 'S'; item5.header.magic[3] = '1';
    item5.header.w = W;
    item5.header.h = H;
    item5.header.q_size = imgSize;
    item5.header.a_size = imgSize;
    item5.header.c_len = 7;
    item5.header.difficulty = 2;
    item5.header.flags = 0;
    item5.header.timestamp = millis() / 1000;
    item5.category = "Math";

    item5.q_image = new uint8_t[imgSize];
    item5.q_image_len = imgSize;
    createMistakeImage(item5.q_image, "8 x 7 = ?", true);

    item5.a_image = new uint8_t[imgSize];
    item5.a_image_len = imgSize;
    createMistakeImage(item5.a_image, "Answer: 56", false);

    int id5 = mistakeSave(item5);
    delete[] item5.q_image;
    delete[] item5.a_image;

    if (id1 > 0 && id2 > 0 && id3 > 0 && id4 > 0 && id5 > 0) {
        Serial.printf("[STORAGE] Seeded 5 default mistakes: ID %d, %d, %d, %d, %d\n", id1, id2, id3, id4, id5);
        return true;
    }

    Serial.println("[STORAGE] Failed to seed default mistakes");
    return false;
}
