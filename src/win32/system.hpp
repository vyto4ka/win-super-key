#pragma once

#include "core/config.hpp"

#include <string>

namespace wsk::win32 {

// Paths are plain std::wstring: std::filesystem alone adds tens of KB to the static exe.
[[nodiscard]] std::wstring get_executable_path();
[[nodiscard]] std::wstring get_config_path();

[[nodiscard]] core::Config load_or_create_config(const std::wstring& path);
bool save_config(const std::wstring& path, const core::Config& cfg);
void open_file_in_editor(const std::wstring& path);

[[nodiscard]] bool is_elevated();
[[nodiscard]] bool restart_as_admin();

[[nodiscard]] bool is_autostart_enabled();
bool set_autostart_enabled(bool enable);

} // namespace wsk::win32
