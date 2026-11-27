#include "logger.h"
#include "i18n.h"
#include <cstdio>
#include <algorithm>

namespace {

std::string WideToUtf8(const std::wstring& w) {
    if (w.empty()) return {};
    int needed = WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), nullptr, 0, nullptr, nullptr);
    if (needed <= 0) return {};
    std::string out(needed, '\0');
    WideCharToMultiByte(CP_UTF8, 0, w.data(), static_cast<int>(w.size()), out.data(), needed, nullptr, nullptr);
    return out;
}

void EnsureDirectoryExists(const std::wstring& dir) {
    CreateDirectoryW(dir.c_str(), nullptr);
}

} // namespace

DailyLogger::DailyLogger(const AppConfig& cfg) : cfg_(cfg) {
    EnsureDirectoryExists(GetLogsDirectory());
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    currentDate_ = GetDateString(st);
    lastFlushTickMs_ = GetTickCount64();
    lastSummaryTickMs_ = lastFlushTickMs_;
    lastSummaryFileTickMs_ = lastFlushTickMs_;

    const auto& tr = GetStrings(cfg_.language);
    wchar_t header[512] = {};
    swprintf_s(header, tr.logStartFmt,
        GetTimeString(st).c_str(), cfg_.pollIntervalSec, cfg_.alertSpeedMBps, cfg_.alertIops, cfg_.whitelist.size());
    AppendLine(header);
    Flush();
    CleanupOldLogs();
}

DailyLogger::~DailyLogger() {
    Flush();
}

void DailyLogger::UpdateConfig(const AppConfig& cfg) {
    cfg_ = cfg;
    summaryDirty_ = true;
}

std::wstring DailyLogger::GetDateString(const SYSTEMTIME& st) const {
    wchar_t buf[32] = {};
    swprintf_s(buf, L"%04u-%02u-%02u", st.wYear, st.wMonth, st.wDay);
    return buf;
}

std::wstring DailyLogger::GetTimeString(const SYSTEMTIME& st) const {
    wchar_t buf[32] = {};
    swprintf_s(buf, L"%02u:%02u:%02u", st.wHour, st.wMinute, st.wSecond);
    return buf;
}

std::wstring DailyLogger::BuildLogPathForDate(const std::wstring& dateStr) const {
    return GetLogsDirectory() + L"\\disk_io_" + dateStr + L".log";
}

std::wstring DailyLogger::BuildSummaryPathForDate(const std::wstring& dateStr) const {
    return GetLogsDirectory() + L"\\disk_summary_" + dateStr + L".log";
}

std::wstring DailyLogger::GetTodayLogPath() {
    Flush();
    std::wstring path = BuildLogPathForDate(currentDate_);
    if (GetFileAttributesW(path.c_str()) == INVALID_FILE_ATTRIBUTES) {
        EnsureDirectoryExists(GetLogsDirectory());
        HANDLE hf = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hf != INVALID_HANDLE_VALUE) {
            const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
            DWORD written = 0;
            WriteFile(hf, bom, 3, &written, nullptr);
            CloseHandle(hf);
        }
    }
    return path;
}

std::wstring DailyLogger::GetTodaySummaryPath(const DiskMonitorEngine& engine) {
    WriteDailySummaryFile(engine, currentDate_);
    return BuildSummaryPathForDate(currentDate_);
}

void DailyLogger::WriteDailySummaryFile(const DiskMonitorEngine& engine, const std::wstring& dateStrOverride) {
    EnsureDirectoryExists(GetLogsDirectory());
    std::wstring targetDate = dateStrOverride.empty() ? currentDate_ : dateStrOverride;
    std::wstring filePath = BuildSummaryPathForDate(targetDate);

    SYSTEMTIME st = {};
    GetLocalTime(&st);
    const auto& tr = GetStrings(cfg_.language);

    auto allProcs = engine.GetDailyTop(0); // All processes sorted by total bytes desc
    uint64_t grandRead = 0;
    uint64_t grandWrite = 0;
    for (const auto& p : allProcs) {
        grandRead += p.totalReadBytes;
        grandWrite += p.totalWriteBytes;
    }

    std::wstring doc;
    wchar_t line[1024] = {};

    doc += L"==========================================================================================\r\n";
    swprintf_s(line, tr.summaryTitleFmt, targetDate.c_str());
    doc += line;
    doc += L"\r\n";

    swprintf_s(line, tr.summaryMetaFmt, GetDateString(st).c_str(), GetTimeString(st).c_str(), cfg_.whitelist.size());
    doc += line;
    doc += L"\r\n";

    swprintf_s(line, tr.summaryGrandTotalFmt,
        FormatBytes(static_cast<double>(grandRead)).c_str(),
        FormatBytes(static_cast<double>(grandWrite)).c_str(),
        FormatBytes(static_cast<double>(grandRead + grandWrite)).c_str());
    doc += line;
    doc += L"\r\n";
    doc += L"==========================================================================================\r\n";

    if (allProcs.empty()) {
        doc += tr.logNoData;
        doc += L"\r\n";
    } else {
        doc += tr.logTableHeader;
        doc += L"\r\n";
        doc += L"------------------------------------------------------------------------------------------\r\n";
        int rank = 1;
        for (const auto& item : allProcs) {
            swprintf_s(line,
                L"  %2d   | %-24.24s | %-12s | %-12s | %-12s | %-12s | %-8s | %s",
                rank++,
                item.name.c_str(),
                FormatBytes(static_cast<double>(item.totalReadBytes)).c_str(),
                FormatBytes(static_cast<double>(item.totalWriteBytes)).c_str(),
                FormatBytes(static_cast<double>(item.TotalBytes())).c_str(),
                FormatSpeed(item.peakBytesPerSec).c_str(),
                FormatOps(static_cast<double>(item.totalOps)).c_str(),
                item.fullPath.empty() ? L"-" : item.fullPath.c_str());
            doc += line;
            doc += L"\r\n";
        }
    }
    doc += L"==========================================================================================\r\n";

    std::string utf8 = WideToUtf8(doc);
    HANDLE hf = CreateFileW(
        filePath.c_str(),
        GENERIC_WRITE,
        FILE_SHARE_READ,
        nullptr,
        CREATE_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);
    if (hf != INVALID_HANDLE_VALUE) {
        const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
        DWORD written = 0;
        WriteFile(hf, bom, 3, &written, nullptr);
        WriteFile(hf, utf8.data(), static_cast<DWORD>(utf8.size()), &written, nullptr);
        CloseHandle(hf);
    }

    lastSummaryFileTickMs_ = GetTickCount64();
    summaryDirty_ = false;
}

void DailyLogger::AppendLine(const std::wstring& line) {
    pendingUtf8_ += WideToUtf8(line);
    pendingUtf8_ += "\r\n";
}

void DailyLogger::AppendSummaryTable(const std::wstring& title, const std::vector<DailyProcessStat>& topList) {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    const auto& tr = GetStrings(cfg_.language);

    AppendLine(L"------------------------------------------------------------------------------------------");
    AppendLine(L"[" + GetTimeString(st) + L"] " + title);
    if (topList.empty()) {
        AppendLine(tr.logNoData);
    } else {
        AppendLine(tr.logTableHeader);
        int rank = 1;
        for (const auto& item : topList) {
            wchar_t row[1024] = {};
            swprintf_s(row,
                L"  %2d   | %-24.24s | %-12s | %-12s | %-12s | %-12s | %-8s | %s",
                rank++,
                item.name.c_str(),
                FormatBytes(static_cast<double>(item.totalReadBytes)).c_str(),
                FormatBytes(static_cast<double>(item.totalWriteBytes)).c_str(),
                FormatBytes(static_cast<double>(item.TotalBytes())).c_str(),
                FormatSpeed(item.peakBytesPerSec).c_str(),
                FormatOps(static_cast<double>(item.totalOps)).c_str(),
                item.fullPath.empty() ? L"-" : item.fullPath.c_str());
            AppendLine(row);
        }
    }
    AppendLine(L"------------------------------------------------------------------------------------------");
}

bool DailyLogger::OnSample(const SampleResult& sample, DiskMonitorEngine& engine) {
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    std::wstring today = GetDateString(st);
    ULONGLONG nowTick = GetTickCount64();
    const auto& tr = GetStrings(cfg_.language);

    if (!sample.realtime.empty()) {
        summaryDirty_ = true;
    }

    bool rolledOver = false;
    if (today != currentDate_) {
        // Midnight rollover: finalize closing day's summary file and event log
        WriteDailySummaryFile(engine, currentDate_);

        auto topDaily = engine.GetDailyTop(20);
        wchar_t titleBuf[256] = {};
        swprintf_s(titleBuf, tr.logSummaryDaily, currentDate_.c_str());
        AppendSummaryTable(titleBuf, topDaily);
        WriteBufferToFile(BuildLogPathForDate(currentDate_));

        currentDate_ = today;
        lastAlertTickByProc_.clear();
        lastSummaryTickMs_ = nowTick;
        lastFlushTickMs_ = nowTick;
        lastSummaryFileTickMs_ = nowTick;
        summaryDirty_ = false;
        rolledOver = true;

        wchar_t newDayBuf[256] = {};
        swprintf_s(newDayBuf, tr.logNewDayFmt, GetTimeString(st).c_str(), currentDate_.c_str());
        AppendLine(newDayBuf);
        Flush();
        CleanupOldLogs();
    }

    // Check high-IO alert thresholds
    double speedThresholdBps = cfg_.alertSpeedMBps * 1024.0 * 1024.0;
    double iopsThreshold = cfg_.alertIops;
    ULONGLONG cooldownMs = static_cast<ULONGLONG>(cfg_.alertCooldownSec) * 1000ULL;

    for (const auto& proc : sample.realtime) {
        bool highSpeed = (proc.totalBytesPerSec >= speedThresholdBps);
        bool highIops = (proc.totalOpsPerSec >= iopsThreshold);
        if (!highSpeed && !highIops) {
            continue;
        }

        std::wstring alertKey = proc.name + L"#" + std::to_wstring(proc.pid);
        auto it = lastAlertTickByProc_.find(alertKey);
        if (it != lastAlertTickByProc_.end() && (nowTick - it->second) < cooldownMs) {
            continue;
        }
        lastAlertTickByProc_[alertKey] = nowTick;

        std::wstring fullPath = proc.fullPath;
        if (fullPath.empty()) {
            fullPath = engine.ResolveProcessPath(proc.pid, proc.createTime);
        }

        wchar_t line[1024] = {};
        swprintf_s(line, tr.logHighIoFmt,
            GetTimeString(st).c_str(),
            proc.name.c_str(),
            proc.pid,
            FormatSpeed(proc.readBytesPerSec).c_str(),
            FormatSpeed(proc.writeBytesPerSec).c_str(),
            FormatSpeed(proc.totalBytesPerSec).c_str(),
            FormatOps(proc.totalOpsPerSec).c_str(),
            fullPath.empty() ? L"-" : fullPath.c_str());
        AppendLine(line);
    }

    // Periodic summary in event log
    ULONGLONG summaryIntervalMs = static_cast<ULONGLONG>(cfg_.summaryIntervalMin) * 60ULL * 1000ULL;
    if (nowTick - lastSummaryTickMs_ >= summaryIntervalMs) {
        lastSummaryTickMs_ = nowTick;
        auto topDaily = engine.GetDailyTop(15);
        if (!topDaily.empty()) {
            AppendSummaryTable(tr.logSummaryHourly, topDaily);
        }
    }

    // Refresh per-process daily summary file every 5 minutes if anything changed
    if (summaryDirty_ && (nowTick - lastSummaryFileTickMs_ >= 300000ULL)) {
        WriteDailySummaryFile(engine, currentDate_);
    }

    // Buffered flush every 30 seconds if anything is pending
    if (!pendingUtf8_.empty() && (nowTick - lastFlushTickMs_ >= 30000ULL || pendingUtf8_.size() >= 16384)) {
        Flush();
    }

    return rolledOver;
}

void DailyLogger::OnShutdown(const DiskMonitorEngine& engine) {
    WriteDailySummaryFile(engine, currentDate_);

    const auto& tr = GetStrings(cfg_.language);
    auto topDaily = engine.GetDailyTop(15);
    if (!topDaily.empty()) {
        AppendSummaryTable(tr.logSummaryExit, topDaily);
    }
    SYSTEMTIME st = {};
    GetLocalTime(&st);
    wchar_t exitLine[256] = {};
    swprintf_s(exitLine, tr.logShutdown, GetTimeString(st).c_str());
    AppendLine(exitLine);
    Flush();
}

void DailyLogger::Flush() {
    if (pendingUtf8_.empty()) return;
    WriteBufferToFile(BuildLogPathForDate(currentDate_));
    lastFlushTickMs_ = GetTickCount64();
}

void DailyLogger::WriteBufferToFile(const std::wstring& filePath) {
    if (pendingUtf8_.empty()) return;

    EnsureDirectoryExists(GetLogsDirectory());
    bool isNewFile = (GetFileAttributesW(filePath.c_str()) == INVALID_FILE_ATTRIBUTES);

    HANDLE hf = CreateFileW(
        filePath.c_str(),
        FILE_APPEND_DATA,
        FILE_SHARE_READ | FILE_SHARE_WRITE,
        nullptr,
        OPEN_ALWAYS,
        FILE_ATTRIBUTE_NORMAL,
        nullptr);

    if (hf == INVALID_HANDLE_VALUE) {
        return;
    }

    DWORD written = 0;
    if (isNewFile) {
        const unsigned char bom[3] = {0xEF, 0xBB, 0xBF};
        WriteFile(hf, bom, 3, &written, nullptr);
    }

    WriteFile(hf, pendingUtf8_.data(), static_cast<DWORD>(pendingUtf8_.size()), &written, nullptr);
    CloseHandle(hf);
    pendingUtf8_.clear();
}

void DailyLogger::CleanupByPattern(const std::wstring& pattern) {
    WIN32_FIND_DATAW fd = {};
    HANDLE hFind = FindFirstFileW(pattern.c_str(), &fd);
    if (hFind == INVALID_HANDLE_VALUE) return;

    FILETIME nowFt = {};
    GetSystemTimeAsFileTime(&nowFt);
    ULARGE_INTEGER nowUi = {};
    nowUi.LowPart = nowFt.dwLowDateTime;
    nowUi.HighPart = nowFt.dwHighDateTime;

    const ULONGLONG maxAge100Ns = static_cast<ULONGLONG>(cfg_.logRetentionDays) * 24ULL * 3600ULL * 10000000ULL;

    do {
        if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) continue;
        ULARGE_INTEGER fileUi = {};
        fileUi.LowPart = fd.ftLastWriteTime.dwLowDateTime;
        fileUi.HighPart = fd.ftLastWriteTime.dwHighDateTime;
        if (nowUi.QuadPart > fileUi.QuadPart && (nowUi.QuadPart - fileUi.QuadPart) > maxAge100Ns) {
            std::wstring full = GetLogsDirectory() + L"\\" + fd.cFileName;
            DeleteFileW(full.c_str());
        }
    } while (FindNextFileW(hFind, &fd));

    FindClose(hFind);
}

void DailyLogger::CleanupOldLogs() {
    if (cfg_.logRetentionDays <= 0) return;
    CleanupByPattern(GetLogsDirectory() + L"\\disk_io_*.log");
    CleanupByPattern(GetLogsDirectory() + L"\\disk_summary_*.log");
}
