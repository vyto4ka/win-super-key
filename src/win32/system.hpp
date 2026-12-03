#pragma once

#include "core/config.hpp"

#include <filesystem>

namespace wsk::win32 {

[[nodiscard]] std::filesystem::path get_executable_path();
[[nodiscard]] std::filesystem::path get_config_path();

[[nodiscard]] core::Config load_or_create_config(const std::filesystem::path& path);
bool save_config(const std::filesystem::path& path, const core::Config& cfg);
void open_file_in_editor(const std::filesystem::path& path);

[[nodiscard]] bool is_elevated();
[[nodiscard]] bool restart_as_admin();

[[nodiscard]] bool is_autostart_enabled();
bool set_autostart_enabled(bool enable);

} // namespace wsk::win32
