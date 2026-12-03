#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace wsk::core {

enum class Modifier {
    Win,
    LeftWin,
    RightWin,
    Alt,
    LeftAlt,
};

struct Config {
    Modifier modifier = Modifier::Win;
    bool enabled = true;

    bool bring_to_front = true;
    bool unmaximize_on_drag = true;
    bool ignore_fullscreen = true;
    int32_t drag_threshold_px = 0;
    int32_t snap_distance_px = 16;

    std::vector<std::string> blacklist_processes;
    std::vector<std::string> blacklist_classes;

    bool operator==(const Config&) const = default;
};

[[nodiscard]] std::string_view modifier_to_string(Modifier mod);
[[nodiscard]] std::optional<Modifier> modifier_from_string(std::string_view text);

[[nodiscard]] Config parse_ini(std::string_view content);
[[nodiscard]] std::string serialize_ini(const Config& config);

[[nodiscard]] bool is_in_list_case_insensitive(const std::vector<std::string>& list,
                                               std::string_view value);

} // namespace wsk::core
