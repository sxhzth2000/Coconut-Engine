//
// UIPass 内部共享: 窗口标题常量 + 面板通用小工具
//
// 仅被 pass/ui/ui_*.cpp 包含, 不进公共头。
//

#pragma once

#include <algorithm>
#include <cctype>
#include <string>

namespace Coconut {

    // 窗口标题统一在此定义:
    // DockBuilder 按标题匹配窗口, 两处各写一份字符串会导致默认停靠静默失效
    // (曾出现 DockBuilderDockWindow("Scene") 但窗口实际叫 "Scene Inspector (ECS)")。
    namespace ui_window {
        inline constexpr const char* k_main   = "Coconut Engine";
        inline constexpr const char* k_scene  = "Scene Inspector";
        inline constexpr const char* k_assets = "Assets";
    }  // namespace ui_window

    namespace ui_detail {

        inline std::string toLower(std::string s) {
            std::transform(s.begin(), s.end(), s.begin(),
                           [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
            return s;
        }

        // 不区分大小写的子串匹配; lower_needle 必须已是小写
        inline bool containsIgnoreCase(const std::string& haystack, const std::string& lower_needle) {
            if (lower_needle.empty()) {
                return true;
            }
            return toLower(haystack).find(lower_needle) != std::string::npos;
        }

    }  // namespace ui_detail

}  // namespace Coconut
