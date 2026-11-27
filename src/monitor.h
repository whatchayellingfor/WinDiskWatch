#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
#include <vector>
#include <unordered_map>

struct ProcessKey {
    DWORD pid = 0;
    int64_t createTime = 0;

    bool operator==(const ProcessKey& o) const {
        return pid == o.pid && createTime == o.createTime;
    }
};

struct ProcessKeyHash {
    size_t operator()(const ProcessKey& k) const {
        return std::hash<uint64_t>()((static_cast<uint64_t>(k.pid) << 32) ^ static_cast<uint64_t>(k.createTime));
    }
};

struct RealtimeProcessInfo {
    DWORD pid = 0;
    int64_t createTime = 0;
    std::wstring name;
    std::wstring fullPath;

    double readBytesPerSec = 0.0;
    double writeBytesPerSec = 0.0;
    double totalBytesPerSec = 0.0;
    double readOpsPerSec = 0.0;
    double writeOpsPerSec = 0.0;
    double totalOpsPerSec = 0.0;
};

struct DailyProcessStat {
    std::wstring name;
    std::wstring fullPath;
    DWORD lastPid = 0;

    uint64_t totalReadBytes = 0;
    uint64_t totalWriteBytes = 0;
    uint64_t totalOps = 0;
    double peakBytesPerSec = 0.0;
    double peakOpsPerSec = 0.0;
    SYSTEMTIME lastActiveTime = {};

    uint64_t TotalBytes() const { return totalReadBytes + totalWriteBytes; }
};

struct SampleResult {
    double elapsedSec = 0.0;
    double systemReadBytesPerSec = 0.0;
    double systemWriteBytesPerSec = 0.0;
    double systemTotalOpsPerSec = 0.0;
    std::vector<RealtimeProcessInfo> realtime; // Active non-whitelisted processes this tick
};

class DiskMonitorEngine {
public:
    DiskMonitorEngine();
    ~DiskMonitorEngine() = default;

    // Update process whitelist; immediately removes newly whitelisted names from daily stats.
    void SetWhitelist(const std::vector<std::wstring>& whitelist);

    // Take one snapshot of all processes and compute deltas since previous call.
    SampleResult Sample();

    // Return Top-N daily cumulative stats aggregated by process name, sorted by TotalBytes descending.
    // Pass maxCount == 0 to return all recorded processes.
    std::vector<DailyProcessStat> GetDailyTop(size_t maxCount) const;

    // Reset daily cumulative counters (e.g., at midnight rollover).
    void ResetDailyStats();

    // Resolve and cache full path for a process (lazy, called only when needed).
    std::wstring ResolveProcessPath(DWORD pid, int64_t createTime);

private:
    struct PrevSnapshot {
        uint64_t readBytes = 0;
        uint64_t writeBytes = 0;
        uint64_t readOps = 0;
        uint64_t writeOps = 0;
        std::wstring name;
        std::wstring fullPath;
        bool pathQueried = false;
    };

    std::vector<BYTE> queryBuffer_;
    std::vector<std::wstring> whitelist_;
    std::unordered_map<ProcessKey, PrevSnapshot, ProcessKeyHash> prevMap_;
    std::unordered_map<std::wstring, DailyProcessStat> dailyMap_; // key: lowercase process name
    ULONGLONG lastSampleTickMs_ = 0;
    bool initialized_ = false;
};

// Formatting helpers
std::wstring FormatBytes(double bytes);
std::wstring FormatSpeed(double bytesPerSec);
std::wstring FormatOps(double ops);
