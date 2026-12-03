#include "core/config.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>

namespace wsk::core {

namespace {

std::string_view trim(std::string_view sv) {
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.front()))) {
        sv.remove_prefix(1);
    }
    while (!sv.empty() && std::isspace(static_cast<unsigned char>(sv.back()))) {
        sv.remove_suffix(1);
    }
    return sv;
}

std::string to_lower_ascii(std::string_view sv) {
    std::string out;
    out.reserve(sv.size());
    for (char ch : sv) {
        out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(ch))));
    }
    return out;
}

std::optional<bool> parse_bool(std::string_view value) {
    const std::string lower = to_lower_ascii(trim(value));
    if (lower == "true" || lower == "1" || lower == "yes" || lower == "on") {
        return true;
    }
    if (lower == "false" || lower == "0" || lower == "no" || lower == "off") {
        return false;
    }
    return std::nullopt;
}

std::optional<int32_t> parse_int(std::string_view value) {
    value = trim(value);
    if (value.empty()) {
        return std::nullopt;
    }
    int32_t parsed = 0;
    const auto [ptr, ec] = std::from_chars(value.data(), value.data() + value.size(), parsed);
    if (ec != std::errc{} || ptr != value.data() + value.size()) {
        return std::nullopt;
    }
    return parsed;
}

std::vector<std::string> parse_csv(std::string_view value) {
    std::vector<std::string> result;
    size_t start = 0;
    while (start <= value.size()) {
        const size_t comma = value.find(',', start);
        const std::string_view token =
            (comma == std::string_view::npos) ? value.substr(start) : value.substr(start, comma - start);
        const std::string_view cleaned = trim(token);
        if (!cleaned.empty()) {
            result.emplace_back(cleaned);
        }
        if (comma == std::string_view::npos) {
            break;
        }
        start = comma + 1;
    }
    return result;
}

std::string join_csv(const std::vector<std::string>& items) {
    std::string out;
    for (size_t i = 0; i < items.size(); ++i) {
        if (i > 0) {
            out += ", ";
        }
        out += items[i];
    }
    return out;
}

} // namespace

std::string_view modifier_to_string(Modifier mod) {
    switch (mod) {
    case Modifier::Win:
        return "win";
    case Modifier::LeftWin:
        return "lwin";
    case Modifier::RightWin:
        return "rwin";
    case Modifier::Alt:
        return "alt";
    case Modifier::LeftAlt:
        return "lalt";
    }
    return "win";
}

std::optional<Modifier> modifier_from_string(std::string_view text) {
    const std::string lower = to_lower_ascii(trim(text));
    if (lower == "win") {
        return Modifier::Win;
    }
    if (lower == "lwin") {
        return Modifier::LeftWin;
    }
    if (lower == "rwin") {
        return Modifier::RightWin;
    }
    if (lower == "alt") {
        return Modifier::Alt;
    }
    if (lower == "lalt") {
        return Modifier::LeftAlt;
    }
    return std::nullopt;
}

Config parse_ini(std::string_view content) {
    Config cfg;
    std::string section;

    // A UTF-8 BOM (PowerShell 5.1, Notepad's "UTF-8 with BOM") would hide the first section header.
    if (content.starts_with("\xEF\xBB\xBF")) {
        content.remove_prefix(3);
    }

    size_t pos = 0;
    while (pos < content.size()) {
        size_t eol = content.find('\n', pos);
        if (eol == std::string_view::npos) {
            eol = content.size();
        }

        std::string_view line = content.substr(pos, eol - pos);
        if (!line.empty() && line.back() == '\r') {
            line.remove_suffix(1);
        }
        line = trim(line);
        pos = (eol < content.size()) ? (eol + 1) : content.size();

        if (line.empty() || line.front() == '#' || line.front() == ';') {
            continue;
        }

        if (line.front() == '[' && line.back() == ']') {
            section = to_lower_ascii(trim(line.substr(1, line.size() - 2)));
            continue;
        }

        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }

        const std::string key = to_lower_ascii(trim(line.substr(0, eq)));
        const std::string_view value = trim(line.substr(eq + 1));

        if (section == "general") {
            if (key == "modifier") {
                if (const auto mod = modifier_from_string(value)) {
                    cfg.modifier = *mod;
                }
            } else if (key == "enabled") {
                if (const auto flag = parse_bool(value)) {
                    cfg.enabled = *flag;
                }
            }
        } else if (section == "behavior") {
            if (key == "bring_to_front") {
                if (const auto flag = parse_bool(value)) {
                    cfg.bring_to_front = *flag;
                }
            } else if (key == "unmaximize_on_drag") {
                if (const auto flag = parse_bool(value)) {
                    cfg.unmaximize_on_drag = *flag;
                }
            } else if (key == "ignore_fullscreen") {
                if (const auto flag = parse_bool(value)) {
                    cfg.ignore_fullscreen = *flag;
                }
            } else if (key == "drag_threshold_px") {
                if (const auto px = parse_int(value)) {
                    cfg.drag_threshold_px = std::clamp(*px, 0, 100);
                }
            } else if (key == "snap_distance_px") {
                if (const auto px = parse_int(value)) {
                    cfg.snap_distance_px = std::clamp(*px, 0, 100);
                }
            }
        } else if (section == "blacklist") {
            if (key == "processes") {
                cfg.blacklist_processes = parse_csv(value);
            } else if (key == "classes") {
                cfg.blacklist_classes = parse_csv(value);
            }
        }
    }

    return cfg;
}

std::string serialize_ini(const Config& config) {
    // Plain concatenation, not std::ostringstream: iostreams bloat the static exe by ~100 KB.
    const auto flag = [](bool value) { return std::string(value ? "true" : "false"); };
    return "[general]\n"
           "# Модификатор: win | lwin | rwin | alt | lalt\n"
           "modifier = " + std::string(modifier_to_string(config.modifier)) + "\n"
           "enabled = " + flag(config.enabled) + "\n\n"
           "[behavior]\n"
           "bring_to_front = " + flag(config.bring_to_front) + "\n"
           "unmaximize_on_drag = " + flag(config.unmaximize_on_drag) + "\n"
           "ignore_fullscreen = " + flag(config.ignore_fullscreen) + "\n"
           "drag_threshold_px = " + std::to_string(config.drag_threshold_px) + "\n"
           "# Прилипание к краям экрана при перетаскивании, в пикселях (0 = выключено)\n"
           "snap_distance_px = " + std::to_string(config.snap_distance_px) + "\n\n"
           "[blacklist]\n"
           "processes = " + join_csv(config.blacklist_processes) + "\n"
           "classes = " + join_csv(config.blacklist_classes) + "\n";
}

bool is_in_list_case_insensitive(const std::vector<std::string>& list, std::string_view value) {
    const std::string target = to_lower_ascii(value);
    return std::any_of(list.begin(), list.end(), [&](const std::string& item) {
        return to_lower_ascii(item) == target;
    });
}

} // namespace wsk::core
