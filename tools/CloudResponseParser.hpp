#pragma once

#include <string>
#include <vector>

#include "CarMsg.hpp"

// ── 云端 LLM 响应解析 + schema 白名单校验 ──
// 纵深防御第二道：本地意图校验 → 云端 schema 校验（本文件）→ car_core SAFETY_BLOCK。
// 输入为 vLLM/OpenAI 兼容 /v1/chat/completions 的完整 HTTP 响应体，
// 输出可执行指令列表（非法 action 剔除并记录）或自然语言回复。

struct CloudAction {
    ModId mod;
    uint8_t item;
    uint8_t value;
    std::string field;  // 原始字段名，用于执行回显
};

enum class CloudParseResult {
    kActions,  // 响应意图为车控指令：actions 含至少一条可执行指令（非法项已剔除并记入 errMsg）
    kReply,    // 自然语言回复（闲聊/咨询，非车控指令）
    kInvalid   // 响应结构非法（无 choices/message/content），不可用
};

class CloudResponseParser {
public:
    // rawResp: HTTP 响应体（JSON）
    // 输出：actions（kActions 时有效）、reply（kReply 时有效）、errMsg（校验剔除/错误说明）
    // 语义：
    //   kActions + actions 非空      → 执行这些指令，errMsg 可能含被剔除的非法项说明
    //   kActions + actions 为空      → 模型意图是车控但全部非法（errMsg
    //   说明原因），上层不得执行任何动作 kReply                        → 打印 reply 给用户 kInvalid
    //   → 上层提示"AI 响应解析失败"
    static CloudParseResult parse(const std::string& rawResp, std::vector<CloudAction>& actions,
                                  std::string& reply, std::string& errMsg);
};
