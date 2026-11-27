#include "i18n.h"
#include "version.h"
#include <windows.h>
#include <cwctype>

namespace {

const UiStrings kZhStrings = {
    // Window & Buttons
    APP_NAME_W L" " APP_VERSION_SHORT_W L" - 磁盘读写排行",
    L"实时排行",
    L"今日累计",
    L"置顶常驻",
    L"今日汇总",
    L"正在采样...",
    L"系统总计  读: %s  写: %s",
    L"路径: ",
    L"提示：点击列标题可排序，右键程序可打开位置或加入白名单",

    // Columns (Realtime)
    L"#",
    L"进程名",
    L"PID",
    L"读取/秒",
    L"写入/秒",
    L"总计/秒",
    L"IOPS/秒",

    // Columns (Daily)
    L"峰值速率",
    L"今日读取",
    L"今日写入",
    L"今日总计",
    L"累计IOPS",

    // Tray Tooltip & Menu
    APP_NAME_W L" " APP_VERSION_SHORT_W L" 磁盘监控",
    L"总读: %s | 总写: %s",
    L"最高: %s (%s)",
    L"显示磁盘读写排行",
    L"隐藏排行窗口",
    L"打开今日汇总 (按进程总计)",
    L"打开今日事件日志",
    L"打开日志文件夹",
    L"打开配置文件 (config.ini)",
    L"重新加载配置",
    L"语言 / Language",
    L"简体中文",
    L"English",
    L"开机自启动",
    L"退出 " APP_NAME_W,

    // ListView Context Menu
    L"打开文件所在位置",
    L"复制程序完整路径",
    L"加入白名单 (排除此进程)",

    // Log strings
    L"[%s] [启动] " APP_NAME_W L" " APP_VERSION_SHORT_W L" 已启动 (采样间隔=%ds, 告警阈值=%.1f MB/s 或 %.0f IOPS, 白名单=%zu项)",
    L"[%s] [新的一天] 开始记录 %s 磁盘读写日志",
    L"[%s] [高读写] %s (PID:%lu) | 读:%s | 写:%s | 总计:%s | IOPS:%s/s | 路径:%s",
    L"[%s] [退出] " APP_NAME_W L" 正常退出",
    L"[定时汇总] 今日累计磁盘读写 Top 15",
    L"[每日总结] %s 磁盘读写累计 Top 20",
    L"[退出汇总] 今日累计磁盘读写 Top 15",
    L"  (暂无显著磁盘读写记录)",
    L"  排名 | 进程名                   | 当日读取     | 当日写入     | 当日总计     | 峰值速率     | 累计IOPS | 路径",
    APP_NAME_W L" " APP_VERSION_SHORT_W L" 每日进程磁盘读写总计 (%s)",
    L"最后更新: %s %s  |  白名单规则: %zu 项",
    L"今日监控总计: 读取 %s | 写入 %s | 总计 %s"
};

const UiStrings kEnStrings = {
    // Window & Buttons
    APP_NAME_W L" " APP_VERSION_SHORT_W L" - Disk I/O Ranking",
    L"Real-time",
    L"Today Total",
    L"Pin on Top",
    L"Summary",
    L"Sampling...",
    L"Total  R: %s  W: %s",
    L"Path: ",
    L"Tip: Click column headers to sort; right-click a process to open location or whitelist",

    // Columns (Realtime)
    L"#",
    L"Process",
    L"PID",
    L"Read/s",
    L"Write/s",
    L"Total/s",
    L"IOPS/s",

    // Columns (Daily)
    L"Peak Rate",
    L"Read Today",
    L"Write Today",
    L"Total Today",
    L"Total IOPS",

    // Tray Tooltip & Menu
    APP_NAME_W L" " APP_VERSION_SHORT_W,
    L"R: %s | W: %s",
    L"Top: %s (%s)",
    L"Show Disk I/O Ranking",
    L"Hide Ranking Window",
    L"Open Today's Summary (By Process)",
    L"Open Today's Event Log",
    L"Open Logs Folder",
    L"Open Config (config.ini)",
    L"Reload Config",
    L"Language / 语言",
    L"简体中文",
    L"English",
    L"Start with Windows",
    L"Exit " APP_NAME_W,

    // ListView Context Menu
    L"Open File Location",
    L"Copy Full Path",
    L"Add to Whitelist (Ignore Process)",

    // Log strings
    L"[%s] [START] " APP_NAME_W L" " APP_VERSION_SHORT_W L" started (interval=%ds, threshold=%.1f MB/s or %.0f IOPS, whitelist=%zu)",
    L"[%s] [NEW_DAY] Starting disk I/O log for %s",
    L"[%s] [HIGH_IO] %s (PID:%lu) | R:%s | W:%s | Total:%s | IOPS:%s/s | Path:%s",
    L"[%s] [EXIT] " APP_NAME_W L" exited cleanly",
    L"[HOURLY SUMMARY] Today's Cumulative Disk I/O Top 15",
    L"[DAILY SUMMARY] %s Cumulative Disk I/O Top 20",
    L"[EXIT SUMMARY] Today's Cumulative Disk I/O Top 15",
    L"  (No significant disk I/O recorded)",
    L"  Rank | Process                  | Read Today   | Write Today  | Total Today  | Peak Rate    | Ops      | Path",
    APP_NAME_W L" " APP_VERSION_SHORT_W L" Daily Disk I/O Summary by Process (%s)",
    L"Last Updated: %s %s  |  Whitelist Rules: %zu",
    L"Monitored Total Today: Read %s | Write %s | Total %s"
};

} // namespace

Language DetectSystemLanguage() {
    LANGID lid = GetUserDefaultUILanguage();
    if (PRIMARYLANGID(lid) == LANG_CHINESE) {
        return Language::Chinese;
    }
    return Language::English;
}

Language ParseLanguageSetting(const std::wstring& value) {
    std::wstring lower = value;
    for (auto& ch : lower) ch = static_cast<wchar_t>(towlower(ch));
    if (lower == L"en" || lower == L"en-us" || lower == L"english") {
        return Language::English;
    }
    if (lower == L"zh" || lower == L"zh-cn" || lower == L"chinese") {
        return Language::Chinese;
    }
    return DetectSystemLanguage();
}

std::wstring LanguageToConfigString(Language lang) {
    return (lang == Language::English) ? L"en" : L"zh";
}

const UiStrings& GetStrings(Language lang) {
    return (lang == Language::English) ? kEnStrings : kZhStrings;
}
