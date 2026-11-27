#include "config.h"
#include <shlwapi.h>
#include <algorithm>
#include <cwctype>

#pragma comment(lib, "shlwapi.lib")

namespace {
constexpr wchar_t kRunRegPath[] = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
constexpr wchar_t kRunValueName[] = L"WinDiskWatch";

double ReadIniDouble(const wchar_t* section, const wchar_t* key, double defaultVal, const std::wstring& path) {
    wchar_t buf[64] = {};
    DWORD len = GetPrivateProfileStringW(section, key, L"", buf, 64, path.c_str());
    if (len == 0) return defaultVal;
    try {
        return std::stod(buf);
    } catch (...) {
        return defaultVal;
    }
}

std::wstring TrimW(const std::wstring& s) {
    size_t start = 0;
    while (start < s.size() && iswspace(s[start])) ++start;
    size_t end = s.size();
    while (end > start && iswspace(s[end - 1])) --end;
    return s.substr(start, end - start);
}

std::wstring ToLowerW(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(towlower(ch));
    return out;
}

std::vector<std::wstring> ParseWhitelistString(const std::wstring& raw) {
    std::vector<std::wstring> list;
    std::wstring token;
    auto pushToken = [&]() {
        std::wstring trimmed = TrimW(token);
        if (!trimmed.empty()) {
            std::wstring low = ToLowerW(trimmed);
            if (std::find(list.begin(), list.end(), low) == list.end()) {
                list.push_back(std::move(low));
            }
        }
        token.clear();
    };
    for (wchar_t ch : raw) {
        if (ch == L',' || ch == L';' || ch == L'|') {
            pushToken();
        } else {
            token.push_back(ch);
        }
    }
    pushToken();
    return list;
}

bool WildcardMatchLower(const wchar_t* pat, const wchar_t* str) {
    while (*pat) {
        if (*pat == L'*') {
            while (*pat == L'*') ++pat;
            if (!*pat) return true;
            while (*str) {
                if (WildcardMatchLower(pat, str)) return true;
                ++str;
            }
            return false;
        }
        if (!*str || (*pat != L'?' && *pat != *str)) {
            return false;
        }
        ++pat;
        ++str;
    }
    return *str == L'\0';
}

} // namespace

std::wstring GetExePath() {
    wchar_t path[MAX_PATH] = {};
    DWORD len = GetModuleFileNameW(nullptr, path, MAX_PATH);
    return std::wstring(path, len);
}

std::wstring GetExeDirectory() {
    std::wstring exe = GetExePath();
    size_t pos = exe.find_last_of(L"\\/");
    if (pos == std::wstring::npos) return L".";
    return exe.substr(0, pos);
}

std::wstring GetConfigPath() {
    return GetExeDirectory() + L"\\config.ini";
}

std::wstring GetLogsDirectory() {
    return GetExeDirectory() + L"\\logs";
}

AppConfig LoadOrCreateConfig() {
    AppConfig cfg;
    cfg.language = DetectSystemLanguage();
    std::wstring path = GetConfigPath();

    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            const char* defaultIni =
                "; WinDiskWatch Configuration / WinDiskWatch 配置文件\r\n"
                "[General]\r\n"
                "; Language: auto, zh, en (default: auto)\r\n"
                "Language=auto\r\n"
                "\r\n"
                "[Monitor]\r\n"
                "; Sampling interval in seconds (1 - 60, default 2)\r\n"
                "PollIntervalSec=2\r\n"
                "; High disk I/O alert threshold in MB/s (Read + Write, default 5.0)\r\n"
                "AlertSpeedMBps=5.0\r\n"
                "; High IOPS alert threshold in ops/s (catches small-file disk scanners, default 500)\r\n"
                "AlertIops=500\r\n"
                "; Cooldown in seconds before logging the same process again (default 60)\r\n"
                "AlertCooldownSec=60\r\n"
                "; Periodic Top-15 summary interval in minutes (default 60)\r\n"
                "SummaryIntervalMin=60\r\n"
                "; Keep daily logs for N days, 0 = keep forever (default 30)\r\n"
                "LogRetentionDays=30\r\n"
                "; Max rows shown in the popup ranking window (default 25)\r\n"
                "TopDisplayCount=25\r\n"
                "\r\n"
                "[Filter]\r\n"
                "; Process name whitelist (comma-separated, case-insensitive, supports * wildcard)\r\n"
                "; 进程白名单（逗号分隔，不区分大小写，支持 * 通配符，例如排除浏览器和下载软件）\r\n"
                "; Example: Whitelist=chrome.exe,msedge.exe,firefox.exe,qbittorrent.exe,Thunder*.exe\r\n"
                "Whitelist=\r\n";
            DWORD written = 0;
            WriteFile(hf, defaultIni, static_cast<DWORD>(strlen(defaultIni)), &written, nullptr);
            CloseHandle(hf);
        }
        return cfg;
    }

    wchar_t langBuf[32] = {};
    GetPrivateProfileStringW(L"General", L"Language", L"auto", langBuf, 32, path.c_str());
    cfg.languageRaw = TrimW(langBuf);
    cfg.language = ParseLanguageSetting(cfg.languageRaw);

    cfg.pollIntervalSec = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(L"Monitor", L"PollIntervalSec", cfg.pollIntervalSec, path.c_str())),
        1, 60);
    cfg.alertSpeedMBps = std::clamp(
        ReadIniDouble(L"Monitor", L"AlertSpeedMBps", cfg.alertSpeedMBps, path),
        0.1, 10000.0);
    cfg.alertIops = std::clamp(
        ReadIniDouble(L"Monitor", L"AlertIops", cfg.alertIops, path),
        10.0, 1000000.0);
    cfg.alertCooldownSec = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(L"Monitor", L"AlertCooldownSec", cfg.alertCooldownSec, path.c_str())),
        5, 3600);
    cfg.summaryIntervalMin = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(L"Monitor", L"SummaryIntervalMin", cfg.summaryIntervalMin, path.c_str())),
        5, 1440);
    cfg.logRetentionDays = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(L"Monitor", L"LogRetentionDays", cfg.logRetentionDays, path.c_str())),
        0, 3650);
    cfg.topDisplayCount = std::clamp(
        static_cast<int>(GetPrivateProfileIntW(L"Monitor", L"TopDisplayCount", cfg.topDisplayCount, path.c_str())),
        5, 100);

    std::vector<wchar_t> wlBuf(8192, L'\0');
    DWORD wlLen = GetPrivateProfileStringW(L"Filter", L"Whitelist", L"", wlBuf.data(), static_cast<DWORD>(wlBuf.size()), path.c_str());
    if (wlLen > 0) {
        cfg.whitelist = ParseWhitelistString(std::wstring(wlBuf.data(), wlLen));
    }

    return cfg;
}

bool SaveLanguageSetting(Language lang) {
    std::wstring path = GetConfigPath();
    std::wstring val = LanguageToConfigString(lang);
    return WritePrivateProfileStringW(L"General", L"Language", val.c_str(), path.c_str()) == TRUE;
}

bool AppendProcessToWhitelist(const std::wstring& processName, AppConfig& cfg) {
    std::wstring trimmed = TrimW(processName);
    if (trimmed.empty()) return false;
    std::wstring low = ToLowerW(trimmed);
    if (std::find(cfg.whitelist.begin(), cfg.whitelist.end(), low) == cfg.whitelist.end()) {
        cfg.whitelist.push_back(low);
    }

    std::wstring joined;
    for (size_t i = 0; i < cfg.whitelist.size(); ++i) {
        if (i > 0) joined += L",";
        joined += cfg.whitelist[i];
    }
    return WritePrivateProfileStringW(L"Filter", L"Whitelist", joined.c_str(), GetConfigPath().c_str()) == TRUE;
}

bool IsProcessWhitelisted(const std::wstring& processName, const std::vector<std::wstring>& whitelist) {
    if (whitelist.empty() || processName.empty()) return false;
    std::wstring lowName = ToLowerW(processName);
    for (const auto& pat : whitelist) {
        if (pat.empty()) continue;
        if (WildcardMatchLower(pat.c_str(), lowName.c_str())) {
            return true;
        }
        // Convenience: if user wrote "chrome" without ".exe", also match "chrome.exe"
        if (pat.find(L'.') == std::wstring::npos && pat.find(L'*') == std::wstring::npos) {
            if (lowName == pat + L".exe") {
                return true;
            }
        }
    }
    return false;
}

bool IsAutoStartEnabled() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_QUERY_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    DWORD type = 0;
    DWORD size = 0;
    LSTATUS st = RegQueryValueExW(hKey, kRunValueName, nullptr, &type, nullptr, &size);
    RegCloseKey(hKey);
    return (st == ERROR_SUCCESS && (type == REG_SZ || type == REG_EXPAND_SZ) && size > sizeof(wchar_t));
}

bool SetAutoStartEnabled(bool enable) {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(HKEY_CURRENT_USER, kRunRegPath, 0, KEY_SET_VALUE, &hKey) != ERROR_SUCCESS) {
        return false;
    }
    LSTATUS st = ERROR_SUCCESS;
    if (enable) {
        std::wstring cmd = L"\"" + GetExePath() + L"\"";
        st = RegSetValueExW(
            hKey,
            kRunValueName,
            0,
            REG_SZ,
            reinterpret_cast<const BYTE*>(cmd.c_str()),
            static_cast<DWORD>((cmd.size() + 1) * sizeof(wchar_t)));
    } else {
        st = RegDeleteValueW(hKey, kRunValueName);
        if (st == ERROR_FILE_NOT_FOUND) st = ERROR_SUCCESS;
    }
    RegCloseKey(hKey);
    return (st == ERROR_SUCCESS);
}
