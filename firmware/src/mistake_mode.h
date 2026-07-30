#ifndef INKSIGHT_MISTAKE_MODE_H
#define INKSIGHT_MISTAKE_MODE_H

#include <Arduino.h>
#include "mistake.h"
#include "config.h"

// ── 错题本模式控制 ─────────────────────────────────────────────────────────────

// 初始化错题本模式
// 在 setup() 中调用
void mistakeModeInit();

// 进入错题本模式
// 显示第一道错题
void mistakeModeEnter();

// 退出错题本模式
void mistakeModeExit();

// ── 按键处理 ─────────────────────────────────────────────────────────────────────

// 处理下一题按键
void mistakeModeNext();

// 处理上一题按键
void mistakeModePrev();

// 处理显示答案按键
void mistakeModeToggleAnswer();

// 处理滚动按键（向上/向下）
void mistakeModeScroll(int delta);

// 处理确认按键（提交评分）
void mistakeModeConfirm();

// ── 状态查询 ─────────────────────────────────────────────────────────────────────

// 检查是否处于错题本模式
bool isInMistakeMode();

// 获取当前错题索引
int getCurrentMistakeIndex();

// 获取错题总数
int getMistakeCount();

// 获取当前显示模式
MistakeDisplayMode getCurrentDisplayMode();

// ── 显示更新 ─────────────────────────────────────────────────────────────────────

// 刷新当前错题显示
void mistakeModeRefresh();

// 加载并显示存储中的最新一道错题
bool mistakeModeShowLatest();

// 局部刷新答案区域
void mistakeModeRefreshAnswer();

// 局部刷新题目滚动区域
void mistakeModeRefreshScroll(int oldOffset, int newOffset);

// ── 主循环处理 ─────────────────────────────────────────────────────────────────────

// 在 loop() 中调用，处理按键事件
// 返回 true 表示有按键事件被处理
bool mistakeModeLoop();

// ── 按键检测 ─────────────────────────────────────────────────────────────────────

// 检测所有错题本按键
// 应该在 loop() 中持续调用
void checkMistakeButtons();

#endif // INKSIGHT_MISTAKE_MODE_H
