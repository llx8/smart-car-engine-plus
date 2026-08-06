#include "IntentParser.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <cstring>

namespace {

// ── UTF-8 工具 ──

size_t utf8CharLen(unsigned char c) {
    if (c < 0x80) return 1;
    if ((c & 0xE0) == 0xC0) return 2;
    if ((c & 0xF0) == 0xE0) return 3;
    return 1;
}

bool contains(const std::string& t, const char* kw) {
    return t.find(kw) != std::string::npos;
}

// 在 pos 处匹配完整中文字符（按字节比较）
bool isChar(const std::string& s, size_t pos, const char* ch) {
    return s.compare(pos, std::strlen(ch), ch) == 0;
}

// ── 分句：标点/空白作为子句边界 ──
// 动词（开/关）只在子句内生效，避免"打开左后窗，空调调到二十度"中
// "打开"泄漏到空调子句误触发 ac_switch。

std::vector<std::string> splitClauses(const std::string& in) {
    static const char* kCnPunct[] = {
        "，", "。", "！", "？", "、", "；", "：",
        "“", "”", "‘", "’", "～", "…"
    };
    std::vector<std::string> clauses;
    std::string cur;
    auto flush = [&]() {
        if (!cur.empty()) { clauses.push_back(cur); cur.clear(); }
    };
    for (size_t i = 0; i < in.size();) {
        size_t len = utf8CharLen(static_cast<unsigned char>(in[i]));
        if (len == 1 && (std::isspace(static_cast<unsigned char>(in[i]))
                         || std::ispunct(static_cast<unsigned char>(in[i])))) {
            flush();
            ++i;
            continue;
        }
        bool punct = false;
        for (const char* p : kCnPunct) {
            if (in.compare(i, len, p) == 0) { punct = true; break; }
        }
        if (punct) flush();
        else cur.append(in, i, len);
        i += len;
    }
    flush();
    return clauses;
}

// ── 中文数字解析（覆盖 0-99："七"、"二十"、"二十四"、"两"） ──

int chineseDigitAt(const std::string& s, size_t pos) {
    static const char* kDigits[] = {
        "零", "一", "二", "三", "四", "五", "六", "七", "八", "九"
    };
    for (int i = 0; i < 10; ++i) {
        if (isChar(s, pos, kDigits[i])) return i;
    }
    if (isChar(s, pos, "两")) return 2;
    return -1;
}

bool isCnNumChar(const std::string& s, size_t pos) {
    return chineseDigitAt(s, pos) >= 0 || isChar(s, pos, "十");
}

int parseChineseNumber(const std::string& token) {
    if (token.empty()) return -1;
    size_t shi = token.find("十");
    if (shi == std::string::npos) {
        if (token.size() == 3) return chineseDigitAt(token, 0);
        return -1;  // "二四" 这类连读不支持
    }
    int left = (shi == 0) ? 1 : chineseDigitAt(token, 0);
    if (left < 0) return -1;
    int right = 0;
    if (shi + 3 < token.size()) {
        right = chineseDigitAt(token, shi + 3);
        if (right < 0) return -1;
    }
    return left * 10 + right;
}

// 从 start 向后扫描（窗口 18 字节）提取第一个数字（阿拉伯或中文），失败返回 -1
int extractNumberAfter(const std::string& t, size_t start) {
    const size_t limit = std::min(t.size(), start + 18);
    for (size_t i = start; i < limit;) {
        unsigned char c = static_cast<unsigned char>(t[i]);
        if (std::isdigit(c)) {
            int v = 0;
            while (i < t.size() && std::isdigit(static_cast<unsigned char>(t[i]))) {
                v = v * 10 + (t[i] - '0');
                ++i;
            }
            return v;
        }
        if (c >= 0x80 && isCnNumChar(t, i)) {
            size_t j = i;
            while (j < t.size() && isCnNumChar(t, j)) j += 3;
            return parseChineseNumber(t.substr(i, j - i));
        }
        i += utf8CharLen(c);
    }
    return -1;
}

// 温度量词定位：除"度"外兼容 ASR 常见同音误识别（度→赌/渡/读/杜/肚）
size_t findDegreeUnit(const std::string& t, size_t from = 0) {
    static const char* kUnits[] = {"度", "赌", "渡", "读", "杜", "肚"};
    size_t best = std::string::npos;
    for (const char* u : kUnits) {
        size_t p = t.find(u, from);
        if (p != std::string::npos && (best == std::string::npos || p < best)) {
            best = p;
        }
    }
    return best;
}

// 提取紧邻 pos 之前的数字（如 "二十四度" 中 "度" 前的部分），失败返回 -1
int extractNumberBefore(const std::string& t, size_t pos) {
    if (pos == 0) return -1;
    size_t i = pos;
    while (i > 0 && std::isdigit(static_cast<unsigned char>(t[i - 1]))) --i;
    if (i < pos) return std::atoi(t.substr(i, pos - i).c_str());
    while (i >= 3 && isCnNumChar(t, i - 3)) i -= 3;
    if (i < pos) return parseChineseNumber(t.substr(i, pos - i));
    return -1;
}

// ── 词表 ──

// 否定词：命中即放弃本地解析走云端（宁误杀不错杀——误杀只是多走一次云端，
// 错杀会把"别开窗"执行成开窗，静止时没有 SAFETY_BLOCK 兜底）
const char* kNegations[] = {
    "别", "不要", "不用", "不准", "禁止", "勿", "切勿", "不能"
};

struct KeywordItem {
    const char* kw;
    uint8_t item;
};

// 位置车窗关键词（先于通用"车窗"匹配）
const KeywordItem kWindows[] = {
    {"左前", door_item::kWindowFL},
    {"主驾", door_item::kWindowFL},
    {"右前", door_item::kWindowFR},
    {"副驾", door_item::kWindowFR},
    {"左后", door_item::kWindowRL},
    {"右后", door_item::kWindowRR},
};

void addAction(ParsedIntent& out, ModId mod, uint8_t item, uint8_t value) {
    for (auto& a : out.actions) {
        if (a.mod_id == static_cast<uint8_t>(mod) && a.item_id == item) {
            a.value[0] = value;  // 同字段后说覆盖先说
            return;
        }
    }
    out.actions.push_back(makeReq(mod, CmdType::WRITE, item, value));
}

void addError(ParsedIntent& out, const char* msg) {
    if (out.error.empty()) out.error = msg;
    else { out.error += "；"; out.error += msg; }
}

// ── 单个子句解析 ──
// 返回 false = 子句内开/关动词冲突，本地无法消歧（整体走云端）
bool parseClause(const std::string& t, ParsedIntent& out) {
    const bool hasOpen  = contains(t, "开");
    const bool hasClose = contains(t, "关");
    if (hasOpen && hasClose) return false;

    // 中控锁（先于通用开窗判断："开锁"含"开"）
    if (contains(t, "解锁") || contains(t, "开锁")) {
        addAction(out, ModId::DOOR, door_item::kLock, 0);
    } else if (contains(t, "锁车") || contains(t, "上锁") || contains(t, "锁门")) {
        addAction(out, ModId::DOOR, door_item::kLock, 1);
    }

    // 车窗：位置关键词优先；"车窗"无位置时默认主驾窗（左前）
    uint8_t winItem = door_item::kWindowFL;
    bool winMatched = false;
    for (const auto& w : kWindows) {
        if (contains(t, w.kw) && contains(t, "窗")) {
            winMatched = true;
            winItem = w.item;
            break;
        }
    }
    if (!winMatched && contains(t, "窗") && !contains(t, "天窗")) {
        winMatched = true;  // 通用"车窗/窗户" → 主驾窗
    }
    if (winMatched) {
        // 升/降仅用于车窗语义（"温度升到24度"无"窗"字不会进入此分支）
        if (hasOpen || contains(t, "降")) {
            addAction(out, ModId::DOOR, winItem, 1);
        } else if (hasClose || contains(t, "升")) {
            addAction(out, ModId::DOOR, winItem, 0);
        }
    }
    if (contains(t, "天窗")) {
        addError(out, "天窗暂不支持本地控制");
    }

    // 后备箱
    if (contains(t, "后备箱") || contains(t, "尾箱")) {
        if (hasOpen)      addAction(out, ModId::DOOR, door_item::kTrunk, 1);
        else if (hasClose) addAction(out, ModId::DOOR, door_item::kTrunk, 0);
    }

    // 空调开关
    const bool hasAc = contains(t, "空调");
    if (hasAc) {
        if (hasOpen)      addAction(out, ModId::AC, ac_item::kAcSwitch, 1);
        else if (hasClose) addAction(out, ModId::AC, ac_item::kAcSwitch, 0);
    }

    // 设定温度：需"温度"关键词或"度"量词（防止把"风量三挡"的数字当温度）
    int temp = -1;
    size_t tempKw = t.find("温度");
    if (tempKw != std::string::npos) {
        temp = extractNumberAfter(t, tempKw + std::strlen("温度"));
        if (temp < 0) {
            size_t du = findDegreeUnit(t, tempKw);
            if (du != std::string::npos) temp = extractNumberBefore(t, du);
        }
    } else if (hasAc) {
        size_t du = findDegreeUnit(t);
        if (du != std::string::npos) temp = extractNumberBefore(t, du);
    }
    if (temp >= 0) {
        if (temp >= 16 && temp <= 32) {
            addAction(out, ModId::AC, ac_item::kTargetTemp,
                      static_cast<uint8_t>(temp));
        } else {
            addError(out, "温度范围 16-32 度");
        }
    }

    // 风量 0-7
    size_t fanKw = t.find("风量");
    size_t fanKwLen = std::strlen("风量");
    if (fanKw == std::string::npos) {
        fanKw = t.find("风速");
        fanKwLen = std::strlen("风速");
    }
    if (fanKw != std::string::npos) {
        int fan = extractNumberAfter(t, fanKw + fanKwLen);
        if (fan < 0) {
            if (contains(t, "最大")) fan = 7;
            else if (contains(t, "最小")) fan = 0;
        }
        if (fan >= 0) {
            if (fan <= 7) {
                addAction(out, ModId::AC, ac_item::kFanSpeed,
                          static_cast<uint8_t>(fan));
            } else {
                addError(out, "风量范围 0-7 挡");
            }
        }
    }

    // 内外循环
    if (contains(t, "内循环")) {
        addAction(out, ModId::AC, ac_item::kRecirculation, 1);
    } else if (contains(t, "外循环")) {
        addAction(out, ModId::AC, ac_item::kRecirculation, 0);
    }

    return true;
}

}  // namespace

ParsedIntent IntentParser::parse(const std::string& utterance) {
    ParsedIntent out;
    auto clauses = splitClauses(utterance);
    for (const auto& c : clauses) {
        if (!out.text.empty()) out.text += " ";
        out.text += c;
    }
    if (clauses.empty()) return out;

    // 否定句前置检测（全局，宁可误杀走云端也不错执行）
    for (const auto& c : clauses) {
        for (const char* neg : kNegations) {
            if (contains(c, neg)) return out;
        }
    }

    // 逐子句解析，子句内动词冲突则整体走云端
    for (const auto& c : clauses) {
        if (!parseClause(c, out)) {
            out.actions.clear();
            out.error.clear();
            return out;  // recognized=false
        }
    }

    out.recognized = !out.actions.empty() || !out.error.empty();
    return out;
}
