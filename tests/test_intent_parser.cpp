#include <gtest/gtest.h>

#include "CarMsg.hpp"
#include "IntentParser.hpp"

namespace {

bool hasAction(const ParsedIntent& pi, ModId mod, uint8_t item, uint8_t val) {
    for (const auto& a : pi.actions) {
        if (a.mod_id == static_cast<uint8_t>(mod) && a.item_id == item
            && a.value[0] == val) {
            return true;
        }
    }
    return false;
}

}  // namespace

// ── 车窗 ──

TEST(IntentParserTest, OpenLeftFrontWindow) {
    IntentParser p;
    auto r = p.parse("打开左前窗");
    ASSERT_TRUE(r.recognized);
    ASSERT_EQ(r.actions.size(), 1u);
    EXPECT_TRUE(hasAction(r, ModId::DOOR, door_item::kWindowFL, 1));
}

TEST(IntentParserTest, CloseRightRearWindow) {
    IntentParser p;
    auto r = p.parse("关闭右后窗");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::DOOR, door_item::kWindowRR, 0));
}

TEST(IntentParserTest, GenericWindowDefaultsToDriver) {
    IntentParser p;
    auto r = p.parse("打开车窗");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::DOOR, door_item::kWindowFL, 1));
}

TEST(IntentParserTest, WindowWithPolitenessAndPunctuation) {
    IntentParser p;
    auto r = p.parse("请帮我把副驾车窗打开。");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::DOOR, door_item::kWindowFR, 1));
}

// ── 后备箱 / 中控锁 ──

TEST(IntentParserTest, OpenTrunk) {
    IntentParser p;
    auto r = p.parse("打开后备箱");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::DOOR, door_item::kTrunk, 1));
}

TEST(IntentParserTest, LockAndUnlock) {
    IntentParser p;
    auto lock = p.parse("锁车");
    ASSERT_TRUE(lock.recognized);
    EXPECT_TRUE(hasAction(lock, ModId::DOOR, door_item::kLock, 1));

    auto unlock = p.parse("解锁");
    ASSERT_TRUE(unlock.recognized);
    EXPECT_TRUE(hasAction(unlock, ModId::DOOR, door_item::kLock, 0));
}

// ── 空调 ──

TEST(IntentParserTest, AcOnOff) {
    IntentParser p;
    auto on = p.parse("打开空调");
    ASSERT_TRUE(on.recognized);
    ASSERT_EQ(on.actions.size(), 1u);
    EXPECT_TRUE(hasAction(on, ModId::AC, ac_item::kAcSwitch, 1));

    auto off = p.parse("关空调");
    ASSERT_TRUE(off.recognized);
    EXPECT_TRUE(hasAction(off, ModId::AC, ac_item::kAcSwitch, 0));
}

TEST(IntentParserTest, TempChineseNumber) {
    IntentParser p;
    auto r = p.parse("空调调到二十四度");
    ASSERT_TRUE(r.recognized);
    ASSERT_EQ(r.actions.size(), 1u);  // 无开/关动词 → 不带 ac_switch
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kTargetTemp, 24));
}

TEST(IntentParserTest, TempArabicNumber) {
    IntentParser p;
    auto r = p.parse("温度调到16度");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kTargetTemp, 16));
}

// ASR 同音误识别兼容："度"被识别成"赌"（Vosk small 模型实测发生）
TEST(IntentParserTest, TempAsrHomophone) {
    IntentParser p;
    auto r = p.parse("空调调到二十四赌");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kTargetTemp, 24));
}

TEST(IntentParserTest, ComboAcAndTemp) {
    IntentParser p;
    auto r = p.parse("打开空调调到二十四度");
    ASSERT_TRUE(r.recognized);
    ASSERT_EQ(r.actions.size(), 2u);
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kAcSwitch, 1));
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kTargetTemp, 24));
}

TEST(IntentParserTest, FanChineseNumber) {
    IntentParser p;
    auto r = p.parse("风量三挡");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kFanSpeed, 3));
}

TEST(IntentParserTest, FanArabicNumber) {
    IntentParser p;
    auto r = p.parse("风速调到5");
    ASSERT_TRUE(r.recognized);
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kFanSpeed, 5));
}

TEST(IntentParserTest, Recirculation) {
    IntentParser p;
    auto in = p.parse("打开内循环");
    ASSERT_TRUE(in.recognized);
    EXPECT_TRUE(hasAction(in, ModId::AC, ac_item::kRecirculation, 1));

    auto out = p.parse("切换到外循环");
    ASSERT_TRUE(out.recognized);
    EXPECT_TRUE(hasAction(out, ModId::AC, ac_item::kRecirculation, 0));
}

// ── 数值越界：本地拒绝，不走云端 ──

TEST(IntentParserTest, TempOutOfRangeRejected) {
    IntentParser p;
    auto r = p.parse("温度调到40度");
    EXPECT_TRUE(r.recognized);         // 本地已处理（拒绝）
    EXPECT_TRUE(r.actions.empty());
    EXPECT_FALSE(r.error.empty());
}

TEST(IntentParserTest, FanOutOfRangeRejected) {
    IntentParser p;
    auto r = p.parse("风量九挡");
    EXPECT_TRUE(r.recognized);
    EXPECT_TRUE(r.actions.empty());
    EXPECT_FALSE(r.error.empty());
}

// ── 否定句：绝不本地执行，走云端 ──

TEST(IntentParserTest, NegationGoesToCloud) {
    IntentParser p;
    for (const char* u : {"别开窗", "不要开空调", "别打开后备箱", "不准锁车"}) {
        auto r = p.parse(u);
        EXPECT_FALSE(r.recognized) << u;
        EXPECT_TRUE(r.actions.empty()) << u;
    }
}

// ── 模糊/开放指令：走云端 ──

TEST(IntentParserTest, FuzzyGoesToCloud) {
    IntentParser p;
    for (const char* u : {"今天天气怎么样", "帮我导航去公司", "我想听歌"}) {
        auto r = p.parse(u);
        EXPECT_FALSE(r.recognized) << u;
        EXPECT_TRUE(r.actions.empty()) << u;
    }
}

// ── 消歧与不支持项 ──

TEST(IntentParserTest, ConflictingVerbsGoToCloud) {
    IntentParser p;
    auto r = p.parse("打开车窗然后关上");
    EXPECT_FALSE(r.recognized);
    EXPECT_TRUE(r.actions.empty());
}

TEST(IntentParserTest, SkylightUnsupported) {
    IntentParser p;
    auto r = p.parse("打开天窗");
    EXPECT_FALSE(hasAction(r, ModId::DOOR, door_item::kWindowFL, 1));
    EXPECT_FALSE(r.error.empty());
}

// ── 组合：空调 + 车窗互不干扰 ──

TEST(IntentParserTest, WindowAndTempCombo) {
    IntentParser p;
    auto r = p.parse("打开左后窗，空调调到二十度");
    ASSERT_TRUE(r.recognized);
    ASSERT_EQ(r.actions.size(), 2u);
    EXPECT_TRUE(hasAction(r, ModId::DOOR, door_item::kWindowRL, 1));
    EXPECT_TRUE(hasAction(r, ModId::AC, ac_item::kTargetTemp, 20));
}
