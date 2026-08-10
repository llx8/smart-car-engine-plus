#include "CloudResponseParser.hpp"

#include <nlohmann/json.hpp>

#include "FieldMap.hpp"

using json = nlohmann::json;

// ── 值域 schema：item → 合法范围（与 IntentParser/actuator_srv 规则一致） ──
//   开关类（车窗/后备箱/锁/AC 开关/循环）：0/1
//   风量：0-7；设定温度：16-32
static bool validateValue(ModId mod, uint8_t item, int value, std::string& err) {
    if (value < 0 || value > 255) {
        err = "值越界";
        return false;
    }
    switch (mod) {
        case ModId::DOOR:
            if (value > 1) {
                err = "开关类仅允许 0/1";
                return false;
            }
            break;
        case ModId::AC:
            switch (item) {
                case ac_item::kFanSpeed:
                    if (value > 7) {
                        err = "风量范围 0-7";
                        return false;
                    }
                    break;
                case ac_item::kTargetTemp:
                    if (value < 16 || value > 32) {
                        err = "温度范围 16-32 度";
                        return false;
                    }
                    break;
                default:  // kAcSwitch / kRecirculation
                    if (value > 1) {
                        err = "开关类仅允许 0/1";
                        return false;
                    }
                    break;
            }
            break;
        default:
            err = "未知模块";
            return false;
    }
    return true;
}

CloudParseResult CloudResponseParser::parse(const std::string& rawResp,
                                            std::vector<CloudAction>& actions, std::string& reply,
                                            std::string& errMsg) {
    actions.clear();
    reply.clear();
    errMsg.clear();

    // ── 1. 解析响应体，提取 content ──
    json resp;
    try {
        resp = json::parse(rawResp);
    } catch (...) {
        errMsg = "响应体不是合法 JSON";
        return CloudParseResult::kInvalid;
    }
    if (!resp.contains("choices") || resp["choices"].empty() ||
        !resp["choices"][0].contains("message")) {
        errMsg = "响应缺少 choices[0].message";
        return CloudParseResult::kInvalid;
    }
    std::string content = resp["choices"][0]["message"].value("content", "");
    if (content.empty()) {
        errMsg = "响应 content 为空";
        return CloudParseResult::kInvalid;
    }

    // ── 2. 去掉可能的 markdown 代码块标记 ──
    if (content.find("```") != std::string::npos) {
        auto start = content.find('{');
        auto end = content.rfind('}');
        if (start != std::string::npos && end != std::string::npos) {
            content = content.substr(start, end - start + 1);
        }
    }

    // ── 3. 宽容解析：非 JSON（自然语言回答）→ kReply ──
    auto parsed = json::parse(content, nullptr, false);
    if (parsed.is_discarded()) {
        reply = content;
        return CloudParseResult::kReply;
    }

    // ── 4. 无 actions 字段 → 自然语言回答 ──
    if (!parsed.contains("actions")) {
        reply = content;
        return CloudParseResult::kReply;
    }

    // ── 5. schema 白名单校验：字段名 + 值域，非法项剔除并记录 ──
    for (const auto& a : parsed["actions"]) {
        if (!a.is_object()) {
            errMsg += "action 非对象; ";
            continue;
        }
        std::string field = a.value("field", "");
        int value = a.value("value", -1);
        if (field.empty()) {
            errMsg += "action 缺少 field; ";
            continue;
        }

        ModId mod;
        uint8_t item;
        if (!findField(field, mod, item)) {
            errMsg += "未知字段:" + field + "; ";
            continue;
        }
        std::string verr;
        if (!validateValue(mod, item, value, verr)) {
            errMsg += field + " 值非法(" + verr + "); ";
            continue;
        }
        actions.push_back({mod, item, static_cast<uint8_t>(value), field});
    }

    return CloudParseResult::kActions;
}
