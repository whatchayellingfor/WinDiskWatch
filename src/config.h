#pragma once
#include "i18n.h"
#include <windows.h>
#include <string>
#include <vector>

struct AppConfig {
    Language language = Language::Chinese;
    std::wstring languageRaw = L"auto"; // "auto", "zh", "en"
    int pollIntervalSec = 2;            // Sampling interval (1..60)
    double alertSpeedMBps = 5.0;        // High I/O alert threshold in MB/s (Read + Write)
    double alertIops = 500.0;           // High IOPS alert threshold (Read + Write ops/s)
    int alertCooldownSec = 60;          // Cooldown between repeated alerts for same process
    int summaryIntervalMin = 60;        // Periodic Top-N summary interval in minutes
    int logRetentionDays = 30;          // Delete logs older than N days (0 = keep forever)
    int topDisplayCount = 25;           // Number of top processes to display in UI
    std::vector<std::wstring> whitelist; // Process name patterns to ignore (case-insensitive, supports *)
};

std::wstring GetExeDirectory();
std::wstring GetExePath();
std::wstring GetConfigPath();
std::wstring GetLogsDirectory();

AppConfig LoadOrCreateConfig();
bool SaveLanguageSetting(Language lang);
bool AppendProcessToWhitelist(const std::wstring& processName, AppConfig& cfg);

// Case-insensitive process name matcher (supports '*' wildcard, e.g. "chrome.exe", "aria2*.exe")
bool IsProcessWhitelisted(const std::wstring& processName, const std::vector<std::wstring>& whitelist);

// Auto-start with Windows (HKCU\Software\Microsoft\Windows\CurrentVersion\Run)
bool IsAutoStartEnabled();
bool SetAutoStartEnabled(bool enable);
