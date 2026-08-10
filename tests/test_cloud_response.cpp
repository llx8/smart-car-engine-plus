// 云端 LLM 响应解析 + schema 白名单校验 单元测试
// 覆盖：正常解析 / 自然语言回复 / markdown 剥离 / 值域校验 / 未知字段 / 混合剔除 / 非法响应
#include <gtest/gtest.h>
#include <nlohmann/json.hpp>

#include "CloudResponseParser.hpp"

using json = nlohmann::json;

// 构造 vLLM/OpenAI 兼容响应体（自动转义 content 中的引号）
static std::string makeResp(const std::string& content) {
    json body;
    body["choices"] = json::array({{{"message", {{"content", content}}}}});
    return body.dump();
}

static void clear(CloudParseResult& rc, std::vector<CloudAction>& a, std::string& r,
                  std::string& e) {
    (void)rc;
    (void)a;
    (void)r;
    (void)e;
}

// ── 正常解析 ──

TEST(CloudResponseTest, SingleAction) {
    auto raw = makeResp(R"({"actions":[{"module":"ac","field":"fan_speed","value":7}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].mod, ModId::AC);
    EXPECT_EQ(actions[0].item, ac_item::kFanSpeed);
    EXPECT_EQ(actions[0].value, 7);
    EXPECT_EQ(actions[0].field, "fan_speed");
    EXPECT_TRUE(err.empty());
}

TEST(CloudResponseTest, MultiAction) {
    auto raw = makeResp(R"({"actions":[{"module":"ac","field":"ac_switch","value":1},
                                        {"module":"ac","field":"target_temp","value":24}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    ASSERT_EQ(actions.size(), 2u);
    EXPECT_EQ(actions[0].field, "ac_switch");
    EXPECT_EQ(actions[1].field, "target_temp");
    EXPECT_EQ(actions[1].value, 24);
}

TEST(CloudResponseTest, DoorLockAction) {
    auto raw = makeResp(R"({"actions":[{"module":"door","field":"lock","value":1}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].item, door_item::kLock);
    EXPECT_EQ(actions[0].value, 1);
}

// ── 自然语言回复（非车控） ──

TEST(CloudResponseTest, NaturalLanguageReply) {
    auto raw = makeResp("今天的天气晴朗，气温适中。");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kReply);
    EXPECT_TRUE(actions.empty());
    EXPECT_EQ(reply, "今天的天气晴朗，气温适中。");
}

TEST(CloudResponseTest, EmptyJsonObjectIsReply) {
    // 模型返回 {} 而非自然语言：无 actions → 按回复处理（打印原文），不执行
    auto raw = makeResp(R"({})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kReply);
    EXPECT_EQ(reply, "{}");
}

// ── markdown 代码块剥离 ──

TEST(CloudResponseTest, MarkdownCodeFenceStripped) {
    auto raw = makeResp(
        "```json\n{\"actions\":[{\"module\":\"ac\",\"field\":\"recirc\",\"value\":0}]}\n```");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    ASSERT_EQ(actions.size(), 1u);
    EXPECT_EQ(actions[0].field, "recirc");
    EXPECT_EQ(actions[0].value, 0);
}

// ── 值域 schema 校验 ──

TEST(CloudResponseTest, RejectFanSpeedOverflow) {
    auto raw = makeResp(R"({"actions":[{"module":"ac","field":"fan_speed","value":9}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    EXPECT_TRUE(actions.empty());  // 全部非法 → 空，上层不得执行
    EXPECT_NE(err.find("风量"), std::string::npos);
}

TEST(CloudResponseTest, RejectTempOutOfRange) {
    auto raw = makeResp(R"({"actions":[{"module":"ac","field":"target_temp","value":40}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    EXPECT_TRUE(actions.empty());
    EXPECT_NE(err.find("温度"), std::string::npos);
}

TEST(CloudResponseTest, TempBoundaries) {
    for (int v : {16, 32}) {
        json act = json::array({{{"module", "ac"}, {"field", "target_temp"}, {"value", v}}});
        auto raw = makeResp(json{{"actions", act}}.dump());
        std::vector<CloudAction> actions;
        std::string reply, err;
        auto rc = CloudResponseParser::parse(raw, actions, reply, err);
        EXPECT_EQ(rc, CloudParseResult::kActions);
        ASSERT_EQ(actions.size(), 1u) << "value=" << v;
        EXPECT_EQ(actions[0].value, v);
    }
    for (int v : {15, 33}) {
        json act = json::array({{{"module", "ac"}, {"field", "target_temp"}, {"value", v}}});
        auto raw = makeResp(json{{"actions", act}}.dump());
        std::vector<CloudAction> actions;
        std::string reply, err;
        auto rc = CloudResponseParser::parse(raw, actions, reply, err);
        EXPECT_TRUE(actions.empty()) << "value=" << v;
    }
}

TEST(CloudResponseTest, RejectSwitchBeyondBinary) {
    // 开关类（中控锁）只允许 0/1，value=2 必须拒绝
    auto raw = makeResp(R"({"actions":[{"module":"door","field":"lock","value":2}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_TRUE(actions.empty());
    EXPECT_NE(err.find("0/1"), std::string::npos);
}

// ── 未知字段 ──

TEST(CloudResponseTest, RejectUnknownField) {
    auto raw = makeResp(R"({"actions":[{"module":"ac","field":"hazard_lights","value":1}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_TRUE(actions.empty());
    EXPECT_NE(err.find("未知字段"), std::string::npos);
}

// ── 混合：合法 + 非法 → 只保留合法，非法记入 errMsg ──

TEST(CloudResponseTest, MixedValidAndInvalid) {
    auto raw = makeResp(R"({"actions":[
        {"module":"ac","field":"fan_speed","value":3},
        {"module":"ac","field":"target_temp","value":99},
        {"module":"door","field":"sunroof","value":1}
    ]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kActions);
    ASSERT_EQ(actions.size(), 1u);  // 只保留 fan_speed=3
    EXPECT_EQ(actions[0].field, "fan_speed");
    EXPECT_NE(err.find("target_temp"), std::string::npos);  // 非法项被记录
    EXPECT_NE(err.find("sunroof"), std::string::npos);
}

TEST(CloudResponseTest, MissingFieldInAction) {
    auto raw = makeResp(R"({"actions":[{"module":"ac","value":1}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_TRUE(actions.empty());
    EXPECT_NE(err.find("field"), std::string::npos);
}

// ── 非法响应体 ──

TEST(CloudResponseTest, MalformedBody) {
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse("not-json-at-all", actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kInvalid);
}

TEST(CloudResponseTest, MissingChoices) {
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(R"({"error":"unauthorized"})", actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kInvalid);
}

TEST(CloudResponseTest, EmptyContent) {
    auto raw = makeResp("");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_EQ(rc, CloudParseResult::kInvalid);
}

// ── 安全：否定/危险语义不应被模型绕过 schema（端到端安全由 SAFETY_BLOCK 兜底） ──

TEST(CloudResponseTest, GearFieldNotInWhitelist) {
    // gear 不在 kFieldMap，即使模型幻觉输出也必须被拒
    auto raw = makeResp(R"({"actions":[{"module":"drive","field":"gear","value":3}]})");
    std::vector<CloudAction> actions;
    std::string reply, err;
    auto rc = CloudResponseParser::parse(raw, actions, reply, err);
    EXPECT_TRUE(actions.empty());
}
