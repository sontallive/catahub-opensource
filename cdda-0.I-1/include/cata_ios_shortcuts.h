#pragma once
#include <algorithm>
#include <string>
#include <vector>

namespace cata_ios_shortcuts {
// Android's menu exclusions and left-aligned navigation order. Identity is
// supplied from the input event, never from its localized display label.
inline bool ignored(const std::string &action) {
    static const std::vector<std::string> names = {
        "UP", "DOWN", "LEFT", "RIGHT", "LEFTUP", "LEFTDOWN", "RIGHTUP", "RIGHTDOWN",
        "QUIT", "CONFIRM", "MOVE_SINGLE_ITEM", "MOVE_ARMOR", "ANY_INPUT", "DELETE_TEMPLATE"
    };
    return std::find(names.begin(), names.end(), action) != names.end();
}
struct candidate {
    std::string id, action, identity, key, label;
    int navigation_rank = 100;
    bool manual = false;
};
inline std::vector<candidate> menu(const std::vector<candidate> &input) {
    std::vector<candidate> result;
    for (const auto &item : input) {
        if (!item.manual && ignored(item.action)) continue;
        if (std::none_of(result.begin(), result.end(), [&](const candidate &other) {
            return item.identity == other.identity;
        })) result.push_back(item);
    }
    std::stable_sort(result.begin(), result.end(), [](const candidate &a, const candidate &b) {
        return a.navigation_rank < b.navigation_rank;
    });
    return result;
}
}
