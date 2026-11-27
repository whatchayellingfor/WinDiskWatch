#include "monitor.h"
#include "config.h"
#include <winternl.h>
#include <algorithm>
#include <cwctype>
#include <cstdio>

namespace {

// Verified Windows Vista+ x64 SYSTEM_PROCESS_INFORMATION layout
typedef struct _FULL_SYSTEM_PROCESS_INFORMATION {
    ULONG NextEntryOffset;
    ULONG NumberOfThreads;
    LARGE_INTEGER WorkingSetPrivateSize;
    ULONG HardFaultCount;
    ULONG NumberOfThreadsHighWatermark;
    ULONGLONG CycleTime;
    LARGE_INTEGER CreateTime;
    LARGE_INTEGER UserTime;
    LARGE_INTEGER KernelTime;
    UNICODE_STRING ImageName;
    LONG BasePriority;
    HANDLE UniqueProcessId;
    HANDLE InheritedFromUniqueProcessId;
    ULONG HandleCount;
    ULONG SessionId;
    ULONG_PTR UniqueProcessKey;
    SIZE_T PeakVirtualSize;
    SIZE_T VirtualSize;
    ULONG PageFaultCount;
    SIZE_T PeakWorkingSetSize;
    SIZE_T WorkingSetSize;
    SIZE_T QuotaPeakPagedPoolUsage;
    SIZE_T QuotaPagedPoolUsage;
    SIZE_T QuotaPeakNonPagedPoolUsage;
    SIZE_T QuotaNonPagedPoolUsage;
    SIZE_T PagefileUsage;
    SIZE_T PeakPagefileUsage;
    SIZE_T PrivatePageCount;
    LARGE_INTEGER ReadOperationCount;
    LARGE_INTEGER WriteOperationCount;
    LARGE_INTEGER OtherOperationCount;
    LARGE_INTEGER ReadTransferCount;
    LARGE_INTEGER WriteTransferCount;
    LARGE_INTEGER OtherTransferCount;
} FULL_SYSTEM_PROCESS_INFORMATION;

typedef NTSTATUS (NTAPI *PFN_NtQuerySystemInformation)(
    SYSTEM_INFORMATION_CLASS SystemInformationClass,
    PVOID SystemInformation,
    ULONG SystemInformationLength,
    PULONG ReturnLength
);

constexpr NTSTATUS kStatusInfoLengthMismatch = static_cast<NTSTATUS>(0xC0000004);

PFN_NtQuerySystemInformation GetNtQueryProc() {
    static PFN_NtQuerySystemInformation fn = []() -> PFN_NtQuerySystemInformation {
        HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
        if (!ntdll) return nullptr;
        return reinterpret_cast<PFN_NtQuerySystemInformation>(
            GetProcAddress(ntdll, "NtQuerySystemInformation"));
    }();
    return fn;
}

std::wstring ToLowerW(const std::wstring& s) {
    std::wstring out = s;
    for (auto& ch : out) ch = static_cast<wchar_t>(towlower(ch));
    return out;
}

std::wstring QueryFullPathNoThrow(DWORD pid) {
    if (pid == 0 || pid == 4) return L"";
    HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
    if (!hProc) return L"";

    wchar_t buf[MAX_PATH * 2] = {};
    DWORD size = static_cast<DWORD>(std::size(buf));
    std::wstring result;
    if (QueryFullProcessImageNameW(hProc, 0, buf, &size) && size > 0) {
        result.assign(buf, size);
    }
    CloseHandle(hProc);
    return result;
}

} // namespace

DiskMonitorEngine::DiskMonitorEngine() {
    queryBuffer_.resize(512 * 1024);
}

void DiskMonitorEngine::SetWhitelist(const std::vector<std::wstring>& whitelist) {
    whitelist_ = whitelist;
    for (auto it = dailyMap_.begin(); it != dailyMap_.end(); ) {
        if (IsProcessWhitelisted(it->second.name, whitelist_)) {
            it = dailyMap_.erase(it);
        } else {
            ++it;
        }
    }
}

std::wstring DiskMonitorEngine::ResolveProcessPath(DWORD pid, int64_t createTime) {
    ProcessKey key{pid, createTime};
    auto it = prevMap_.find(key);
    if (it != prevMap_.end()) {
        if (!it->second.pathQueried) {
            it->second.fullPath = QueryFullPathNoThrow(pid);
            it->second.pathQueried = true;
        }
        return it->second.fullPath;
    }
    return QueryFullPathNoThrow(pid);
}

SampleResult DiskMonitorEngine::Sample() {
    SampleResult res;
    auto pNtQuery = GetNtQueryProc();
    if (!pNtQuery) return res;

    ULONG retLen = 0;
    NTSTATUS st = kStatusInfoLengthMismatch;
    for (int attempt = 0; attempt < 6; ++attempt) {
        st = pNtQuery(
            SystemProcessInformation,
            queryBuffer_.data(),
            static_cast<ULONG>(queryBuffer_.size()),
            &retLen);
        if (st == kStatusInfoLengthMismatch) {
            size_t newSize = (retLen > queryBuffer_.size())
                ? (static_cast<size_t>(retLen) + 128 * 1024)
                : (queryBuffer_.size() * 2);
            queryBuffer_.resize(newSize);
        } else {
            break;
        }
    }

    if (st < 0) return res;

    ULONGLONG nowTick = GetTickCount64();
    double elapsedSec = 0.0;
    if (initialized_ && nowTick > lastSampleTickMs_) {
        elapsedSec = static_cast<double>(nowTick - lastSampleTickMs_) / 1000.0;
    }
    res.elapsedSec = elapsedSec;

    SYSTEMTIME nowLocal = {};
    GetLocalTime(&nowLocal);

    std::unordered_map<ProcessKey, PrevSnapshot, ProcessKeyHash> nextMap;
    nextMap.reserve(prevMap_.size() + 64);

    auto recordActivity = [&](DWORD pid, int64_t createTime, const std::wstring& name,
                              PrevSnapshot& snap, uint64_t dRead, uint64_t dWrite,
                              uint64_t dReadOps, uint64_t dWriteOps) {
        if (IsProcessWhitelisted(name, whitelist_)) {
            return;
        }

        uint64_t dTotalBytes = dRead + dWrite;
        uint64_t dTotalOps = dReadOps + dWriteOps;
        if (dTotalBytes == 0 && dTotalOps == 0) return;

        double rBps = static_cast<double>(dRead) / elapsedSec;
        double wBps = static_cast<double>(dWrite) / elapsedSec;
        double tBps = rBps + wBps;
        double rOps = static_cast<double>(dReadOps) / elapsedSec;
        double wOps = static_cast<double>(dWriteOps) / elapsedSec;
        double tOps = rOps + wOps;

        if (!snap.pathQueried && (tBps >= 65536.0 || tOps >= 20.0)) {
            snap.fullPath = QueryFullPathNoThrow(pid);
            snap.pathQueried = true;
        }

        res.systemReadBytesPerSec += rBps;
        res.systemWriteBytesPerSec += wBps;
        res.systemTotalOpsPerSec += tOps;

        RealtimeProcessInfo info;
        info.pid = pid;
        info.createTime = createTime;
        info.name = name;
        info.fullPath = snap.fullPath;
        info.readBytesPerSec = rBps;
        info.writeBytesPerSec = wBps;
        info.totalBytesPerSec = tBps;
        info.readOpsPerSec = rOps;
        info.writeOpsPerSec = wOps;
        info.totalOpsPerSec = tOps;
        res.realtime.push_back(std::move(info));

        // Aggregate daily cumulative totals strictly by lowercase process name
        std::wstring dailyKey = ToLowerW(name);
        auto& daily = dailyMap_[dailyKey];
        if (daily.name.empty()) {
            daily.name = name;
        }
        if (!snap.fullPath.empty()) {
            daily.fullPath = snap.fullPath;
        }
        daily.lastPid = pid;
        daily.totalReadBytes += dRead;
        daily.totalWriteBytes += dWrite;
        daily.totalOps += dTotalOps;
        if (tBps > daily.peakBytesPerSec) daily.peakBytesPerSec = tBps;
        if (tOps > daily.peakOpsPerSec) daily.peakOpsPerSec = tOps;
        daily.lastActiveTime = nowLocal;
    };

    const auto* cur = reinterpret_cast<const FULL_SYSTEM_PROCESS_INFORMATION*>(queryBuffer_.data());
    while (true) {
        DWORD pid = static_cast<DWORD>(reinterpret_cast<uintptr_t>(cur->UniqueProcessId));
        if (pid != 0) {
            int64_t createTime = cur->CreateTime.QuadPart;
            ProcessKey key{pid, createTime};

            uint64_t readBytes = cur->ReadTransferCount.QuadPart > 0 ? static_cast<uint64_t>(cur->ReadTransferCount.QuadPart) : 0;
            uint64_t writeBytes = cur->WriteTransferCount.QuadPart > 0 ? static_cast<uint64_t>(cur->WriteTransferCount.QuadPart) : 0;
            uint64_t readOps = cur->ReadOperationCount.QuadPart > 0 ? static_cast<uint64_t>(cur->ReadOperationCount.QuadPart) : 0;
            uint64_t writeOps = cur->WriteOperationCount.QuadPart > 0 ? static_cast<uint64_t>(cur->WriteOperationCount.QuadPart) : 0;

            std::wstring name;
            if (cur->ImageName.Buffer && cur->ImageName.Length > 0) {
                name.assign(cur->ImageName.Buffer, cur->ImageName.Length / sizeof(wchar_t));
            } else if (pid == 4) {
                name = L"System";
            } else {
                name = L"PID_" + std::to_wstring(pid);
            }

            PrevSnapshot snap;
            snap.readBytes = readBytes;
            snap.writeBytes = writeBytes;
            snap.readOps = readOps;
            snap.writeOps = writeOps;
            snap.name = name;

            auto prevIt = prevMap_.find(key);
            if (prevIt != prevMap_.end()) {
                snap.fullPath = prevIt->second.fullPath;
                snap.pathQueried = prevIt->second.pathQueried;

                if (initialized_ && elapsedSec > 0.05) {
                    uint64_t dRead = (readBytes >= prevIt->second.readBytes) ? (readBytes - prevIt->second.readBytes) : 0;
                    uint64_t dWrite = (writeBytes >= prevIt->second.writeBytes) ? (writeBytes - prevIt->second.writeBytes) : 0;
                    uint64_t dReadOps = (readOps >= prevIt->second.readOps) ? (readOps - prevIt->second.readOps) : 0;
                    uint64_t dWriteOps = (writeOps >= prevIt->second.writeOps) ? (writeOps - prevIt->second.writeOps) : 0;
                    recordActivity(pid, createTime, name, snap, dRead, dWrite, dReadOps, dWriteOps);
                }
            } else if (initialized_ && elapsedSec > 0.05) {
                recordActivity(pid, createTime, name, snap, readBytes, writeBytes, readOps, writeOps);
            }

            nextMap.emplace(key, std::move(snap));
        }

        if (cur->NextEntryOffset == 0) break;
        cur = reinterpret_cast<const FULL_SYSTEM_PROCESS_INFORMATION*>(
            reinterpret_cast<const BYTE*>(cur) + cur->NextEntryOffset);
    }

    prevMap_ = std::move(nextMap);
    lastSampleTickMs_ = nowTick;
    initialized_ = true;

    std::sort(res.realtime.begin(), res.realtime.end(),
        [](const RealtimeProcessInfo& a, const RealtimeProcessInfo& b) {
            if (a.totalBytesPerSec != b.totalBytesPerSec)
                return a.totalBytesPerSec > b.totalBytesPerSec;
            return a.totalOpsPerSec > b.totalOpsPerSec;
        });

    return res;
}

std::vector<DailyProcessStat> DiskMonitorEngine::GetDailyTop(size_t maxCount) const {
    std::vector<DailyProcessStat> list;
    list.reserve(dailyMap_.size());
    for (const auto& kv : dailyMap_) {
        if (kv.second.TotalBytes() > 0 || kv.second.totalOps > 0) {
            list.push_back(kv.second);
        }
    }
    std::sort(list.begin(), list.end(),
        [](const DailyProcessStat& a, const DailyProcessStat& b) {
            if (a.TotalBytes() != b.TotalBytes())
                return a.TotalBytes() > b.TotalBytes();
            return a.totalOps > b.totalOps;
        });
    if (maxCount > 0 && list.size() > maxCount) {
        list.resize(maxCount);
    }
    return list;
}

void DiskMonitorEngine::ResetDailyStats() {
    dailyMap_.clear();
}

std::wstring FormatBytes(double bytes) {
    wchar_t buf[64] = {};
    if (bytes >= 1024.0 * 1024.0 * 1024.0) {
        swprintf_s(buf, L"%.2f GB", bytes / (1024.0 * 1024.0 * 1024.0));
    } else if (bytes >= 1024.0 * 1024.0) {
        swprintf_s(buf, L"%.2f MB", bytes / (1024.0 * 1024.0));
    } else if (bytes >= 1024.0) {
        swprintf_s(buf, L"%.1f KB", bytes / 1024.0);
    } else {
        swprintf_s(buf, L"%.0f B", bytes);
    }
    return buf;
}

std::wstring FormatSpeed(double bytesPerSec) {
    if (bytesPerSec < 1.0) return L"0 B/s";
    return FormatBytes(bytesPerSec) + L"/s";
}

std::wstring FormatOps(double ops) {
    wchar_t buf[64] = {};
    if (ops >= 1000000.0) {
        swprintf_s(buf, L"%.2fM", ops / 1000000.0);
    } else if (ops >= 1000.0) {
        swprintf_s(buf, L"%.1fK", ops / 1000.0);
    } else {
        swprintf_s(buf, L"%.0f", ops);
    }
    return buf;
}
