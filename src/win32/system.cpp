#include "win32/system.hpp"

#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>

#include <iterator>
#include <string>

namespace wsk::win32 {

namespace {

constexpr wchar_t kRunKeyPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"win-super-key";

} // namespace

std::wstring get_executable_path() {
    wchar_t buf[MAX_PATH * 2]{};
    const DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
    if (len == 0) {
        return {};
    }
    return std::wstring(buf, len);
}

std::wstring get_config_path() {
    const std::wstring exe = get_executable_path();
    // Everything up to and including the last separator; empty if there is none.
    const std::wstring portable = exe.substr(0, exe.find_last_of(L"\\/") + 1) + L"config.ini";
    if (GetFileAttributesW(portable.c_str()) != INVALID_FILE_ATTRIBUTES) {
        return portable;
    }

    PWSTR appdata = nullptr;
    if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &appdata)) && appdata) {
        const std::wstring path = std::wstring(appdata) + L"\\win-super-key\\config.ini";
        CoTaskMemFree(appdata);
        return path;
    }
    if (appdata) {
        CoTaskMemFree(appdata);
    }

    return portable;
}

// Win32 file I/O instead of iostreams: they drag ~100 KB of locale machinery into the static exe.
core::Config load_or_create_config(const std::wstring& path) {
    HANDLE file = CreateFileW(path.c_str(),
                              GENERIC_READ,
                              FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr,
                              OPEN_EXISTING,
                              FILE_ATTRIBUTE_NORMAL,
                              nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        const DWORD error = GetLastError();
        core::Config defaults;
        // Only a missing file gets defaults written; a locked or unreadable one must not be overwritten.
        if (error == ERROR_FILE_NOT_FOUND || error == ERROR_PATH_NOT_FOUND) {
            save_config(path, defaults);
        }
        return defaults;
    }

    std::string data;
    char buf[4096];
    DWORD read = 0;
    while (ReadFile(file, buf, sizeof(buf), &read, nullptr) && read > 0) {
        data.append(buf, read);
    }
    CloseHandle(file);
    return core::parse_ini(data);
}

bool save_config(const std::wstring& path, const core::Config& cfg) {
    if (const size_t slash = path.find_last_of(L"\\/"); slash != std::wstring::npos) {
        // Creates every missing directory on the way; an existing one is fine.
        SHCreateDirectoryExW(nullptr, path.substr(0, slash).c_str(), nullptr);
    }

    HANDLE file =
        CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        return false;
    }
    const std::string data = core::serialize_ini(cfg);
    DWORD written = 0;
    const bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
                    written == data.size();
    CloseHandle(file);
    return ok;
}

void open_file_in_editor(const std::wstring& path) {
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

bool is_elevated() {
    HANDLE token = nullptr;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token)) {
        return false;
    }
    TOKEN_ELEVATION elevation{};
    DWORD size = 0;
    const bool ok = GetTokenInformation(token, TokenElevation, &elevation, sizeof(elevation), &size) != 0;
    CloseHandle(token);
    return ok && elevation.TokenIsElevated != 0;
}

bool restart_as_admin() {
    const auto exe = get_executable_path();
    if (exe.empty()) {
        return false;
    }

    SHELLEXECUTEINFOW sei{};
    sei.cbSize = sizeof(sei);
    sei.lpVerb = L"runas";
    sei.lpFile = exe.c_str();
    sei.lpParameters = L"--elevated-restart";
    sei.nShow = SW_SHOWNORMAL;

    return ShellExecuteExW(&sei) != FALSE;
}

bool is_autostart_enabled() {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_QUERY_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    const LONG status = RegQueryValueExW(key, kRunValueName, nullptr, &type, nullptr, nullptr);
    RegCloseKey(key);
    return status == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ);
}

bool set_autostart_enabled(bool enable) {
    HKEY key = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunKeyPath, 0, KEY_SET_VALUE, &key) != ERROR_SUCCESS) {
        return false;
    }

    LONG status = ERROR_SUCCESS;
    if (enable) {
        const std::wstring quoted = L"\"" + get_executable_path() + L"\"";
        const DWORD bytes = static_cast<DWORD>((quoted.size() + 1) * sizeof(wchar_t));
        status = RegSetValueExW(
            key, kRunValueName, 0, REG_SZ, reinterpret_cast<const BYTE*>(quoted.c_str()), bytes);
    } else {
        status = RegDeleteValueW(key, kRunValueName);
        if (status == ERROR_FILE_NOT_FOUND) {
            status = ERROR_SUCCESS;
        }
    }

    RegCloseKey(key);
    return status == ERROR_SUCCESS;
}

} // namespace wsk::win32
