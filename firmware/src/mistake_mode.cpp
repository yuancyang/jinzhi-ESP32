// InkSight Mistake Book - Mode Implementation
// 错题本模式实现，参考 VOCAB_REVIEW 模式

#include "mistake_mode.h"
#include "mistake_storage.h"
#include "display.h"
#include "epd_driver.h"
#include "config.h"
#include "storage.h"
#include <cstring>

// ── 外部变量声明 ─────────────────────────────────────────────────────────────
extern uint8_t imgBuf[];  // 主图像缓冲区，在 main.cpp 中定义

// ── 全局变量 ───────────────────────────────────────────────────────────────

static MistakeModeState gState;
static MistakeItem gCurrentItem;
static bool gModeInitialized = false;

static void releaseCurrentImages() {
    delete[] gCurrentItem.q_image;
    delete[] gCurrentItem.a_image;
    gCurrentItem.q_image = nullptr;
    gCurrentItem.a_image = nullptr;
    gCurrentItem.q_image_len = 0;
    gCurrentItem.a_image_len = 0;
}

static bool loadCurrentMistake(int index) {
    releaseCurrentImages();
    return mistakeLoadByIndex(index, gCurrentItem);
}

// ── 显示布局常量 ─────────────────────────────────────────────────────────────

// 状态栏高度
static constexpr int STATUS_BAR_H = 20;

// 题目区域（上半部分）- 占满屏幕显示题目图片
static int questionRegionY0() {
    return 0;
}

static int questionRegionY1() {
    return H;
}

// 答案区域（下半部分）- 显示答案图片
static int answerRegionY0() {
    return 0;
}

static int answerRegionY1() {
    return H;
}

// ── 辅助函数 ─────────────────────────────────────────────────────────────────

// 清屏为白色
static void clearScreen(uint8_t *buf) {
    memset(buf, 0xFF, IMG_BUF_LEN);
}

// 绘制分隔线（暂时不需要，因为全屏显示图片）
static void drawSeparator(uint8_t *buf, int y) {
    // 不再需要分隔线，题目和答案都是全屏显示
}

// 绘制状态栏（暂时不需要，图片已经包含所有信息）
static void drawStatusBar(uint8_t *buf) {
    // 不再需要状态栏，图片由手机 App 渲染
}

// 绘制题目区域 - 显示题目 BMP 图片
static void drawQuestionRegion(uint8_t *buf) {
    // 清空屏幕
    memset(buf, 0xFF, IMG_BUF_LEN);

    // 如果有题目图片，直接复制到缓冲区
    if (gCurrentItem.q_image && gCurrentItem.q_image_len > 0) {
        // 假设图片是原始 1bpp 数据，大小为 W * H / 8
        size_t expectedSize = (W * H + 7) / 8;
        if (gCurrentItem.q_image_len >= expectedSize) {
            // The panel orientation is handled centrally by epd_driver.
            memcpy(buf, gCurrentItem.q_image, expectedSize);
            return;
            int rowBytes = (W + 7) / 8;
            for (int y = 0; y < H; y++) {
                // 目标位置
                int dstY = H - 1 - y;
                uint8_t *dstRow = buf + dstY * rowBytes;

                for (int x = 0; x < rowBytes; x++) {
                    // 源位置（水平翻转）
                    int srcX = rowBytes - 1 - x;
                    const uint8_t *srcRow = gCurrentItem.q_image + y * rowBytes;
                    uint8_t srcByte = srcRow[srcX];

                    // 位序反转
                    uint8_t dstByte = 0;
                    for (int bit = 0; bit < 8; bit++) {
                        if (srcByte & (1 << bit)) {
                            dstByte |= 1 << (7 - bit);
                        }
                    }
                    dstRow[x] = dstByte;
                }
            }
        } else {
            Serial.printf("[MISTAKE] Question image size mismatch: got %d, expected %d\n",
                         gCurrentItem.q_image_len, expectedSize);
        }
    } else {
        // 没有图片时显示提示
        const char *msg = "No Image";
        drawText(msg, (W - strlen(msg) * 6) / 2, H / 2 - 3, 1);
    }
}

// 绘制答案区域 - 显示答案 BMP 图片
static void drawAnswerRegion(uint8_t *buf, bool show) {
    if (!show) {
        // 不显示答案时显示提示
        const char *hint = "[按答案键查看答案]";
        int hintX = (W - strlen(hint) * 6) / 2;
        int hintY = H / 2 - 3;
        drawText(hint, hintX > 0 ? hintX : 5, hintY, 1);
        return;
    }

    // 显示答案图片
    if (gCurrentItem.a_image && gCurrentItem.a_image_len > 0) {
        size_t expectedSize = (W * H + 7) / 8;
        if (gCurrentItem.a_image_len >= expectedSize) {
            // Keep question and answer buffers in the same logical orientation.
            memcpy(buf, gCurrentItem.a_image, expectedSize);
            return;
            int rowBytes = (W + 7) / 8;
            for (int y = 0; y < H; y++) {
                int dstY = H - 1 - y;
                uint8_t *dstRow = buf + dstY * rowBytes;

                for (int x = 0; x < rowBytes; x++) {
                    int srcX = rowBytes - 1 - x;
                    const uint8_t *srcRow = gCurrentItem.a_image + y * rowBytes;
                    uint8_t srcByte = srcRow[srcX];

                    uint8_t dstByte = 0;
                    for (int bit = 0; bit < 8; bit++) {
                        if (srcByte & (1 << bit)) {
                            dstByte |= 1 << (7 - bit);
                        }
                    }
                    dstRow[x] = dstByte;
                }
            }
        } else {
            Serial.printf("[MISTAKE] Answer image size mismatch: got %d, expected %d\n",
                         gCurrentItem.a_image_len, expectedSize);
        }
    } else {
        // 没有答案图片
        const char *msg = "No Answer";
        drawText(msg, (W - strlen(msg) * 6) / 2, H / 2 - 3, 1);
    }
}

// ── 模式初始化 ─────────────────────────────────────────────────────────────

void mistakeModeInit() {
    if (gModeInitialized) return;

    memset(&gState, 0, sizeof(gState));
    gState.active = false;
    gState.displayMode = MistakeDisplayMode::QUESTION;
    gState.rating = 0;

    gModeInitialized = true;
    Serial.println("[MISTAKE] Mode initialized");
}

// ── 模式控制 ─────────────────────────────────────────────────────────────────

void mistakeModeEnter() {
    if (!gModeInitialized) {
        mistakeModeInit();
    }

    // 检查是否有错题
    gState.totalCount = mistakeGetCount();
    if (gState.totalCount == 0) {
        Serial.println("[MISTAKE] No mistakes available");
        showError("暂无错题");
        return;
    }

    // 加载第一道错题
    gState.currentIndex = 0;
    gState.active = true;
    gState.displayMode = MistakeDisplayMode::QUESTION;
    gState.showAnswer = false;

    if (!loadCurrentMistake(gState.currentIndex)) {
        Serial.println("[MISTAKE] Failed to load first mistake");
        gState.active = false;
        return;
    }

    // 显示第一道错题（题目）
    drawQuestionRegion(imgBuf);
    epdDisplay(imgBuf);
    gState.lastRefreshAt = millis();

    Serial.printf("[MISTAKE] Entered mode, showing mistake %d/%d\n",
                 gState.currentIndex + 1, gState.totalCount);
}

void mistakeModeExit() {
    gState.active = false;
    Serial.println("[MISTAKE] Exited mode");
}

// ── 按键处理 ─────────────────────────────────────────────────────────────────

void mistakeModeNext() {
    if (!gState.active) return;

    // 下一题
    if (gState.currentIndex < gState.totalCount - 1) {
        gState.currentIndex++;
        gState.displayMode = MistakeDisplayMode::QUESTION;
        gState.showAnswer = false;

        if (!loadCurrentMistake(gState.currentIndex)) {
            Serial.println("[MISTAKE] Failed to load mistake");
            return;
        }

        mistakeModeRefresh();
    } else {
        Serial.println("[MISTAKE] Already at last mistake");
    }
}

void mistakeModePrev() {
    if (!gState.active) return;

    // 上一题
    if (gState.currentIndex > 0) {
        gState.currentIndex--;
        gState.displayMode = MistakeDisplayMode::QUESTION;
        gState.showAnswer = false;

        if (!loadCurrentMistake(gState.currentIndex)) {
            Serial.println("[MISTAKE] Failed to load mistake");
            return;
        }

        mistakeModeRefresh();
    } else {
        Serial.println("[MISTAKE] Already at first mistake");
    }
}

void mistakeModeToggleAnswer() {
    if (!gState.active) return;

    gState.showAnswer = !gState.showAnswer;
    mistakeModeRefreshAnswer();
}

void mistakeModeScroll(int delta) {
    // 不再需要滚动功能，图片由手机 App 渲染成固定大小
    // 保留函数空实现以避免编译错误
}

void mistakeModeConfirm() {
    if (!gState.active) return;

    // 如果还没有评分，假设当前为"掌握"
    if (gState.rating == 0) {
        gState.rating = 3; // 默认为掌握
    }

    // 更新掌握程度 - 使用正确的 ID
    int id = gCurrentItem.id;
    mistakeUpdateMastery(id, gState.rating);
    mistakeIncrementReviewCount(id);

    Serial.printf("[MISTAKE] Marked mistake ID %d as mastery level %d\n", id, gState.rating);

    // 移到下一题
    mistakeModeNext();
}

// ── 状态查询 ─────────────────────────────────────────────────────────────────

bool isInMistakeMode() {
    return gState.active;
}

int getCurrentMistakeIndex() {
    return gState.currentIndex;
}

int getMistakeCount() {
    return gState.totalCount;
}

MistakeDisplayMode getCurrentDisplayMode() {
    return gState.displayMode;
}

// ── 显示更新 ─────────────────────────────────────────────────────────────────

void mistakeModeRefresh() {
    if (!gState.active) return;

    // 显示题目
    drawQuestionRegion(imgBuf);
    epdDisplay(imgBuf);
    gState.lastRefreshAt = millis();

    Serial.printf("[MISTAKE] Refreshed mistake %d/%d\n",
                 gState.currentIndex + 1, gState.totalCount);
}

bool mistakeModeShowLatest() {
    if (!gModeInitialized) {
        mistakeModeInit();
    }

    gState.totalCount = mistakeGetCount();
    if (gState.totalCount <= 0) {
        Serial.println("[MISTAKE] No latest mistake available");
        return false;
    }

    gState.currentIndex = gState.totalCount - 1;
    gState.active = true;
    gState.displayMode = MistakeDisplayMode::QUESTION;
    gState.showAnswer = false;
    gState.rating = 0;

    if (!loadCurrentMistake(gState.currentIndex)) {
        Serial.println("[MISTAKE] Failed to load latest mistake");
        gState.active = false;
        return false;
    }

    mistakeModeRefresh();
    Serial.printf("[MISTAKE] Showing latest mistake %d/%d\n",
                  gState.currentIndex + 1, gState.totalCount);
    return true;
}

void mistakeModeRefreshAnswer() {
    if (!gState.active) return;

    // 清空屏幕
    memset(imgBuf, 0xFF, IMG_BUF_LEN);

    // 显示答案或提示
    drawAnswerRegion(imgBuf, gState.showAnswer);

    // 全屏刷新
    epdDisplay(imgBuf);
    gState.lastRefreshAt = millis();

    Serial.printf("[MISTAKE] Refreshed answer (show=%d)\n", gState.showAnswer);
}

// ── 主循环处理 ─────────────────────────────────────────────────────────────

bool mistakeModeLoop() {
    // 无需特殊处理
    return false;
}

// ── 按键检测 ─────────────────────────────────────────────────────────────────

void checkMistakeButtons() {
#if MISTAKE_BUILD
    static unsigned long nextPressStart = 0;
    static unsigned long prevPressStart = 0;
    static unsigned long answerPressStart = 0;
    static unsigned long scrollPressStart = 0;

    // 读取按键状态（假设 LOW 表示按下）
    bool nextPressed = (digitalRead(PIN_MISTAKE_NEXT) == LOW);
    bool prevPressed = (digitalRead(PIN_MISTAKE_PREV) == LOW);
    bool answerPressed = (digitalRead(PIN_MISTAKE_ANSWER) == LOW);
    bool scrollPressed = (digitalRead(PIN_MISTAKE_SCROLL) == LOW);

    // 处理下一题按键
    if (nextPressed) {
        if (nextPressStart == 0) {
            nextPressStart = millis();
        } else if (millis() - nextPressStart >= MISTAKE_SHORT_PRESS_MS) {
            // 短按触发
        }
    } else {
        if (nextPressStart > 0) {
            unsigned long duration = millis() - nextPressStart;
            nextPressStart = 0;
            if (duration >= MISTAKE_SHORT_PRESS_MS && duration < MISTAKE_LONG_PRESS_MS) {
                mistakeModeNext();
            }
        }
    }

    // 处理上一题按键
    if (prevPressed) {
        if (prevPressStart == 0) {
            prevPressStart = millis();
        }
    } else {
        if (prevPressStart > 0) {
            unsigned long duration = millis() - prevPressStart;
            prevPressStart = 0;
            if (duration >= MISTAKE_SHORT_PRESS_MS && duration < MISTAKE_LONG_PRESS_MS) {
                mistakeModePrev();
            }
        }
    }

    // 处理答案按键
    if (answerPressed) {
        if (answerPressStart == 0) {
            answerPressStart = millis();
        }
    } else {
        if (answerPressStart > 0) {
            unsigned long duration = millis() - answerPressStart;
            answerPressStart = 0;
            if (duration >= MISTAKE_SHORT_PRESS_MS && duration < MISTAKE_LONG_PRESS_MS) {
                mistakeModeToggleAnswer();
            }
        }
    }

    // 处理掌握确认按键（原滚动按键）
    if (scrollPressed) {
        if (scrollPressStart == 0) {
            scrollPressStart = millis();
        }
    } else {
        if (scrollPressStart > 0) {
            unsigned long duration = millis() - scrollPressStart;
            scrollPressStart = 0;
            if (duration >= MISTAKE_SHORT_PRESS_MS && duration < MISTAKE_LONG_PRESS_MS) {
                // 标记为掌握并进入下一题
                gState.rating = 3; // 掌握
                mistakeModeConfirm();
            }
        }
    }
#endif
}
