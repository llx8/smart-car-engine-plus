#pragma once

#include <string>

#include "CarMsg.hpp"

// ── 可控字段名 → (mod, item) 映射（单点定义） ──
// car_ai（云端 JSON actions 映射）与 IntentParser（本地意图解析）共用本表，
// 避免两份手写映射漂移。

struct FieldMapping {
    const char* name;
    ModId mod;
    uint8_t item;
};

inline const FieldMapping kFieldMap[] = {
    {"left_front",  ModId::DOOR, door_item::kWindowFL},
    {"right_front", ModId::DOOR, door_item::kWindowFR},
    {"left_rear",   ModId::DOOR, door_item::kWindowRL},
    {"right_rear",  ModId::DOOR, door_item::kWindowRR},
    {"trunk",       ModId::DOOR, door_item::kTrunk},
    {"lock",        ModId::DOOR, door_item::kLock},
    {"ac_switch",   ModId::AC,   ac_item::kAcSwitch},
    {"fan_speed",   ModId::AC,   ac_item::kFanSpeed},
    {"target_temp", ModId::AC,   ac_item::kTargetTemp},
    {"recirc",      ModId::AC,   ac_item::kRecirculation},
    {nullptr, ModId::DOOR, 0}
};

inline bool findField(const std::string& name, ModId& mod, uint8_t& item) {
    for (int i = 0; kFieldMap[i].name; ++i) {
        if (name == kFieldMap[i].name) {
            mod  = kFieldMap[i].mod;
            item = kFieldMap[i].item;
            return true;
        }
    }
    return false;
}

// 反向查找：mod/item → 字段名（用于本地解析执行的回显），未找到返回 "unknown"
inline const char* findFieldName(ModId mod, uint8_t item) {
    for (int i = 0; kFieldMap[i].name; ++i) {
        if (kFieldMap[i].mod == mod && kFieldMap[i].item == item) {
            return kFieldMap[i].name;
        }
    }
    return "unknown";
}
