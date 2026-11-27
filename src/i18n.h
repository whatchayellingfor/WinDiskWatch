#pragma once
#include <string>

enum class Language {
    Chinese = 0,
    English = 1
};

struct UiStrings {
    // Window & Buttons
    const wchar_t* windowTitle;
    const wchar_t* btnRealtime;
    const wchar_t* btnDaily;
    const wchar_t* chkPin;
    const wchar_t* btnOpenSummary;
    const wchar_t* lblSampling;
    const wchar_t* lblSystemTotalFmt;   // e.g. L"系统总计  读: %s  写: %s"
    const wchar_t* lblPathPrefix;       // e.g. L"路径: "
    const wchar_t* lblPathHint;

    // Columns (Realtime)
    const wchar_t* colRank;
    const wchar_t* colProcess;
    const wchar_t* colPid;
    const wchar_t* colReadSec;
    const wchar_t* colWriteSec;
    const wchar_t* colTotalSec;
    const wchar_t* colIopsSec;

    // Columns (Daily)
    const wchar_t* colPeakSpeed;
    const wchar_t* colDailyRead;
    const wchar_t* colDailyWrite;
    const wchar_t* colDailyTotal;
    const wchar_t* colDailyIops;

    // Tray Tooltip & Menu
    const wchar_t* trayTipTitle;
    const wchar_t* trayTipReadWriteFmt; // L"总读: %s | 总写: %s"
    const wchar_t* trayTipTopFmt;       // L"最高: %s (%s)"
    const wchar_t* menuShowRanking;
    const wchar_t* menuHideRanking;
    const wchar_t* menuOpenSummary;
    const wchar_t* menuOpenEventLog;
    const wchar_t* menuOpenLogDir;
    const wchar_t* menuOpenConfig;
    const wchar_t* menuReloadConfig;
    const wchar_t* menuLanguage;
    const wchar_t* menuLangZh;
    const wchar_t* menuLangEn;
    const wchar_t* menuAutoStart;
    const wchar_t* menuExit;

    // ListView Context Menu
    const wchar_t* listOpenLocation;
    const wchar_t* listCopyPath;
    const wchar_t* listAddWhitelist;

    // Log strings
    const wchar_t* logStartFmt;         // [%s] [启动] ...
    const wchar_t* logNewDayFmt;        // [%s] [新的一天] ...
    const wchar_t* logHighIoFmt;        // [%s] [高读写] ...
    const wchar_t* logShutdown;         // [退出] ...
    const wchar_t* logSummaryHourly;
    const wchar_t* logSummaryDaily;
    const wchar_t* logSummaryExit;
    const wchar_t* logNoData;
    const wchar_t* logTableHeader;
    const wchar_t* summaryTitleFmt;     // DiskMonitor 每日进程磁盘读写总计 (%s)
    const wchar_t* summaryMetaFmt;      // 最后更新: %s %s  |  白名单规则: %zu 项
    const wchar_t* summaryGrandTotalFmt;// 今日监控总计: 读取 %s | 写入 %s | 总计 %s
};

Language DetectSystemLanguage();
Language ParseLanguageSetting(const std::wstring& value);
std::wstring LanguageToConfigString(Language lang);
const UiStrings& GetStrings(Language lang);
