#pragma once
#include "config.h"
#include "i18n.h"
#include "monitor.h"
#include "logger.h"
#include <windows.h>
#include <shellapi.h>
#include <commctrl.h>
#include <memory>
#include <vector>

class DiskMonitorApp {
public:
    DiskMonitorApp(HINSTANCE hInstance);
    ~DiskMonitorApp();

    bool Initialize();
    int RunMessageLoop();

    // Bring up the ranking popup (e.g., when second instance activates us)
    void ShowPopup();

private:
    enum class ViewMode {
        Realtime = 0,
        DailyTotal = 1
    };

    enum class SortColumn {
        Total = 0,
        Read = 1,
        Write = 2,
        Iops = 3
    };

    static LRESULT CALLBACK WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);
    LRESULT WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    void CreateControls();
    void LayoutControls(int width, int height);
    void ApplyLanguage();
    void SetLanguage(Language lang);

    void CreateTrayIcons();
    void AddTrayIcon();
    void UpdateTrayIconAndTooltip();
    void RemoveTrayIcon();
    void ShowTrayContextMenu();
    void ShowListContextMenu(int itemIndex, POINT screenPt);

    void TogglePopup();
    void HidePopup();
    void PositionPopupNearTray();

    void OnTimerTick();
    void RefreshListView();
    void UpdateColumnHeaders();
    void UpdateSelectedPathStatus();

    void SetViewMode(ViewMode mode);
    void OpenTodaySummary();
    void OpenTodayLog();
    void OpenLogsFolder();
    void OpenConfigFile();
    void ReloadConfig();
    void OpenSelectedProcessLocation();
    void CopySelectedProcessPath();
    void WhitelistSelectedProcess();

    HICON CreateStatusIcon(COLORREF accentColor);

    HINSTANCE hInstance_ = nullptr;
    HWND hwnd_ = nullptr;
    HWND hBtnRealtime_ = nullptr;
    HWND hBtnDaily_ = nullptr;
    HWND hChkPin_ = nullptr;
    HWND hBtnOpenSummary_ = nullptr;
    HWND hLblSummary_ = nullptr;
    HWND hListView_ = nullptr;
    HWND hLblPath_ = nullptr;
    HFONT hFontUi_ = nullptr;
    HFONT hFontBold_ = nullptr;

    HICON hIconIdle_ = nullptr;
    HICON hIconActive_ = nullptr;
    HICON hIconAlert_ = nullptr;
    HICON hCurrentTrayIcon_ = nullptr;

    NOTIFYICONDATAW nid_ = {};
    bool trayAdded_ = false;
    UINT taskbarCreatedMsg_ = 0;

    AppConfig cfg_;
    DiskMonitorEngine engine_;
    std::unique_ptr<DailyLogger> logger_;

    SampleResult lastSample_;
    std::vector<DailyProcessStat> lastDailyCache_;

    ViewMode viewMode_ = ViewMode::Realtime;
    SortColumn sortCol_ = SortColumn::Total;
    bool pinned_ = false;
    int dpi_ = 96;

    int Scale(int px) const { return MulDiv(px, dpi_, 96); }
};
