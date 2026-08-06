#pragma once

#include <string>
#include <vector>

#include "CarMsg.hpp"

// ── 本地意图解析结果 ──
struct ParsedIntent {
    bool recognized = false;         // false = 本地未命中（含否定句），走云端兜底
    std::vector<CarMsgReq> actions;  // recognized=true 且校验通过的可执行指令
    std::string text;                // 归一化文本（供云端复用）
    std::string error;               // 本地拒绝原因（如数值越界提示）；非空 = 有指令被本地拒绝
};

// 本地车控意图解析：规则硬编码（有限语法），无第三方依赖。
// 解析顺序：归一化 → 否定词前置检测 → 关键词匹配 → 中文/阿拉伯数字提取 → 数值校验。
class IntentParser {
public:
    IntentParser() = default;
    ParsedIntent parse(const std::string& utterance);
};
