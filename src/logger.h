#pragma once
#include "config.h"
#include "monitor.h"
#include <string>
#include <vector>
#include <unordered_map>

class DailyLogger {
public:
    explicit DailyLogger(const AppConfig& cfg);
    ~DailyLogger();

    void UpdateConfig(const AppConfig& cfg);

    // Process one monitor sample: checks date rollover, logs high-IO alerts,
    // refreshes per-process daily summary file, and flushes event log buffer.
    // Returns true if a midnight date rollover occurred (caller should reset daily stats).
    bool OnSample(const SampleResult& sample, DiskMonitorEngine& engine);

    // Write shutdown summary, refresh summary file, and flush remaining buffered lines.
    void OnShutdown(const DiskMonitorEngine& engine);

    // Force immediate flush to today's event log file.
    void Flush();

    // Refresh today's per-process summary file immediately (disk_summary_YYYY-MM-DD.log).
    void WriteDailySummaryFile(const DiskMonitorEngine& engine, const std::wstring& dateStrOverride = L"");

    // Path to today's chronological event log file (disk_io_YYYY-MM-DD.log).
    std::wstring GetTodayLogPath();

    // Path to today's per-process cumulative summary file (disk_summary_YYYY-MM-DD.log).
    std::wstring GetTodaySummaryPath(const DiskMonitorEngine& engine);

private:
    std::wstring GetDateString(const SYSTEMTIME& st) const;
    std::wstring GetTimeString(const SYSTEMTIME& st) const;
    std::wstring BuildLogPathForDate(const std::wstring& dateStr) const;
    std::wstring BuildSummaryPathForDate(const std::wstring& dateStr) const;
    void AppendLine(const std::wstring& line);
    void AppendSummaryTable(const std::wstring& title, const std::vector<DailyProcessStat>& topList);
    void WriteBufferToFile(const std::wstring& filePath);
    void CleanupOldLogs();
    void CleanupByPattern(const std::wstring& pattern);

    AppConfig cfg_;
    std::wstring currentDate_;
    std::string pendingUtf8_;
    ULONGLONG lastFlushTickMs_ = 0;
    ULONGLONG lastSummaryTickMs_ = 0;
    ULONGLONG lastSummaryFileTickMs_ = 0;
    bool summaryDirty_ = false;
    std::unordered_map<std::wstring, ULONGLONG> lastAlertTickByProc_;
};
