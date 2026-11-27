#include "ui.h"
#include <windowsx.h>
#include <algorithm>
#include <cstdio>

#pragma comment(lib, "comctl32.lib")
#pragma comment(lib, "shell32.lib")
#pragma comment(lib, "user32.lib")
#pragma comment(lib, "gdi32.lib")
#pragma comment(lib, "advapi32.lib")

// Enable modern Windows Common Controls v6 visual styles
#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

constexpr wchar_t kWindowClass[] = L"WinDiskWatchPopupWindowClass";
constexpr UINT kWmTrayIcon = WM_APP + 1;
constexpr UINT_PTR kTimerPollId = 1001;

// Control IDs
constexpr int kIdBtnRealtime    = 101;
constexpr int kIdBtnDaily       = 102;
constexpr int kIdChkPin         = 103;
constexpr int kIdBtnOpenSummary = 104;
constexpr int kIdListView       = 105;

// Tray menu IDs
constexpr int kIdMenuShow        = 201;
constexpr int kIdMenuOpenSummary = 202;
constexpr int kIdMenuOpenLog     = 203;
constexpr int kIdMenuOpenLogDir  = 204;
constexpr int kIdMenuOpenConfig  = 205;
constexpr int kIdMenuReloadCfg   = 206;
constexpr int kIdMenuLangZh      = 207;
constexpr int kIdMenuLangEn      = 208;
constexpr int kIdMenuAutoStart   = 209;
constexpr int kIdMenuExit        = 210;

// ListView context menu IDs
constexpr int kIdListOpenLoc   = 301;
constexpr int kIdListCopyPath  = 302;
constexpr int kIdListWhitelist = 303;

UINT GetShowInstanceMessage() {
    static UINT msg = RegisterWindowMessageW(L"WinDiskWatch_ShowPopup_Msg");
    return msg;
}

void CopyTextToClipboard(HWND hwnd, const std::wstring& text) {
    if (text.empty()) return;
    if (!OpenClipboard(hwnd)) return;
    EmptyClipboard();
    size_t bytes = (text.size() + 1) * sizeof(wchar_t);
    HGLOBAL hMem = GlobalAlloc(GMEM_MOVEABLE, bytes);
    if (hMem) {
        void* ptr = GlobalLock(hMem);
        if (ptr) {
            memcpy(ptr, text.c_str(), bytes);
            GlobalUnlock(hMem);
            SetClipboardData(CF_UNICODETEXT, hMem);
        } else {
            GlobalFree(hMem);
        }
    }
    CloseClipboard();
}

int GetWindowDpiSafe(HWND hwnd) {
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32) {
        using PFN_GetDpiForWindow = UINT(WINAPI*)(HWND);
        auto fn = reinterpret_cast<PFN_GetDpiForWindow>(GetProcAddress(user32, "GetDpiForWindow"));
        if (fn && hwnd) {
            UINT d = fn(hwnd);
            if (d > 0) return static_cast<int>(d);
        }
    }
    HDC hdc = GetDC(hwnd);
    int d = hdc ? GetDeviceCaps(hdc, LOGPIXELSX) : 96;
    if (hdc) ReleaseDC(hwnd, hdc);
    return d > 0 ? d : 96;
}

} // namespace

DiskMonitorApp::DiskMonitorApp(HINSTANCE hInstance) : hInstance_(hInstance) {}

DiskMonitorApp::~DiskMonitorApp() {
    RemoveTrayIcon();
    if (logger_) {
        logger_->OnShutdown(engine_);
    }
    if (hFontUi_) DeleteObject(hFontUi_);
    if (hFontBold_) DeleteObject(hFontBold_);
    if (hIconIdle_) DestroyIcon(hIconIdle_);
    if (hIconActive_) DestroyIcon(hIconActive_);
    if (hIconAlert_) DestroyIcon(hIconAlert_);
}

HICON DiskMonitorApp::CreateStatusIcon(COLORREF accentColor) {
    const int size = 32;
    BITMAPV5HEADER bi = {};
    bi.bV5Size = sizeof(bi);
    bi.bV5Width = size;
    bi.bV5Height = -size;
    bi.bV5Planes = 1;
    bi.bV5BitCount = 32;
    bi.bV5Compression = BI_BITFIELDS;
    bi.bV5RedMask = 0x00FF0000;
    bi.bV5GreenMask = 0x0000FF00;
    bi.bV5BlueMask = 0x000000FF;
    bi.bV5AlphaMask = 0xFF000000;

    void* bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HBITMAP hColor = CreateDIBSection(screenDc, reinterpret_cast<BITMAPINFO*>(&bi), DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);
    if (!hColor || !bits) return nullptr;

    auto* px = static_cast<uint32_t*>(bits);
    memset(px, 0, size * size * sizeof(uint32_t));

    auto makeArgb = [](BYTE a, COLORREF c) -> uint32_t {
        return (static_cast<uint32_t>(a) << 24) |
               (static_cast<uint32_t>(GetRValue(c)) << 16) |
               (static_cast<uint32_t>(GetGValue(c)) << 8) |
               static_cast<uint32_t>(GetBValue(c));
    };

    uint32_t bodyCol = makeArgb(255, RGB(40, 46, 56));
    uint32_t borderCol = makeArgb(255, RGB(195, 205, 220));
    uint32_t platterCol = makeArgb(255, RGB(70, 82, 98));
    uint32_t accent = makeArgb(255, accentColor);

    for (int y = 2; y <= 29; ++y) {
        for (int x = 3; x <= 28; ++x) {
            bool isCorner = ((x == 3 || x == 28) && (y == 2 || y == 29));
            if (isCorner) continue;
            bool isBorder = (x == 3 || x == 28 || y == 2 || y == 29);
            px[y * size + x] = isBorder ? borderCol : bodyCol;
        }
    }

    for (int y = 5; y <= 22; ++y) {
        for (int x = 7; x <= 24; ++x) {
            double dx = x - 15.5;
            double dy = y - 13.5;
            double d2 = dx * dx + dy * dy;
            if (d2 <= 56.0 && d2 >= 6.0) {
                px[y * size + x] = platterCol;
            } else if (d2 < 6.0) {
                px[y * size + x] = borderCol;
            }
        }
    }

    for (int y = 24; y <= 26; ++y) {
        for (int x = 6; x <= 25; ++x) {
            px[y * size + x] = accent;
        }
    }

    HBITMAP hMask = CreateBitmap(size, size, 1, 1, nullptr);
    ICONINFO ii = {};
    ii.fIcon = TRUE;
    ii.hbmMask = hMask;
    ii.hbmColor = hColor;
    HICON hIcon = CreateIconIndirect(&ii);

    DeleteObject(hColor);
    DeleteObject(hMask);
    return hIcon;
}

void DiskMonitorApp::CreateTrayIcons() {
    hIconIdle_ = CreateStatusIcon(RGB(46, 204, 113));
    hIconActive_ = CreateStatusIcon(RGB(52, 152, 219));
    hIconAlert_ = CreateStatusIcon(RGB(231, 76, 60));
    hCurrentTrayIcon_ = hIconIdle_;
}

bool DiskMonitorApp::Initialize() {
    INITCOMMONCONTROLSEX icc = { sizeof(icc), ICC_LISTVIEW_CLASSES | ICC_STANDARD_CLASSES };
    InitCommonControlsEx(&icc);

    cfg_ = LoadOrCreateConfig();
    engine_.SetWhitelist(cfg_.whitelist);
    logger_ = std::make_unique<DailyLogger>(cfg_);
    CreateTrayIcons();

    taskbarCreatedMsg_ = RegisterWindowMessageW(L"TaskbarCreated");

    WNDCLASSEXW wc = {};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = &DiskMonitorApp::WndProcStatic;
    wc.hInstance = hInstance_;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kWindowClass;
    wc.hIcon = hIconIdle_;
    wc.hIconSm = hIconIdle_;
    if (!RegisterClassExW(&wc)) {
        return false;
    }

    const auto& tr = GetStrings(cfg_.language);
    hwnd_ = CreateWindowExW(
        WS_EX_TOOLWINDOW | WS_EX_TOPMOST,
        kWindowClass,
        tr.windowTitle,
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_THICKFRAME,
        CW_USEDEFAULT, CW_USEDEFAULT,
        740, 470,
        nullptr, nullptr, hInstance_, this);

    if (!hwnd_) {
        return false;
    }

    dpi_ = GetWindowDpiSafe(hwnd_);
    SetWindowPos(hwnd_, nullptr, 0, 0, Scale(760), Scale(470), SWP_NOMOVE | SWP_NOZORDER);

    CreateControls();
    ApplyLanguage();

    RECT rc = {};
    GetClientRect(hwnd_, &rc);
    LayoutControls(rc.right - rc.left, rc.bottom - rc.top);

    AddTrayIcon();

    engine_.Sample();
    SetTimer(hwnd_, kTimerPollId, static_cast<UINT>(cfg_.pollIntervalSec * 1000), nullptr);

    return true;
}

void DiskMonitorApp::CreateControls() {
    int fontHeight = -MulDiv(9, dpi_, 72);
    hFontUi_ = CreateFontW(fontHeight, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");
    hFontBold_ = CreateFontW(fontHeight, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
        DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
        DEFAULT_PITCH | FF_DONTCARE, L"Microsoft YaHei UI");

    auto setFont = [&](HWND h, HFONT f) {
        if (h && f) SendMessageW(h, WM_SETFONT, reinterpret_cast<WPARAM>(f), TRUE);
    };

    const auto& tr = GetStrings(cfg_.language);

    hBtnRealtime_ = CreateWindowW(L"BUTTON", tr.btnRealtime,
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 82, 26, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnRealtime)), hInstance_, nullptr);

    hBtnDaily_ = CreateWindowW(L"BUTTON", tr.btnDaily,
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 86, 26, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnDaily)), hInstance_, nullptr);

    hChkPin_ = CreateWindowW(L"BUTTON", tr.chkPin,
        WS_CHILD | WS_VISIBLE | BS_AUTOCHECKBOX,
        0, 0, 86, 26, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdChkPin)), hInstance_, nullptr);

    hBtnOpenSummary_ = CreateWindowW(L"BUTTON", tr.btnOpenSummary,
        WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
        0, 0, 86, 26, hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdBtnOpenSummary)), hInstance_, nullptr);

    hLblSummary_ = CreateWindowW(L"STATIC", tr.lblSampling,
        WS_CHILD | WS_VISIBLE | SS_RIGHT | SS_CENTERIMAGE,
        0, 0, 240, 26, hwnd_, nullptr, hInstance_, nullptr);

    hListView_ = CreateWindowExW(
        WS_EX_CLIENTEDGE,
        WC_LISTVIEWW,
        L"",
        WS_CHILD | WS_VISIBLE | LVS_REPORT | LVS_SINGLESEL | LVS_SHOWSELALWAYS,
        0, 0, 100, 100,
        hwnd_, reinterpret_cast<HMENU>(static_cast<INT_PTR>(kIdListView)), hInstance_, nullptr);

    ListView_SetExtendedListViewStyle(
        hListView_,
        LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER | LVS_EX_GRIDLINES);

    hLblPath_ = CreateWindowW(L"STATIC", tr.lblPathHint,
        WS_CHILD | WS_VISIBLE | SS_LEFT | SS_PATHELLIPSIS | SS_CENTERIMAGE,
        0, 0, 300, 22, hwnd_, nullptr, hInstance_, nullptr);

    setFont(hBtnRealtime_, hFontBold_);
    setFont(hBtnDaily_, hFontUi_);
    setFont(hChkPin_, hFontUi_);
    setFont(hBtnOpenSummary_, hFontUi_);
    setFont(hLblSummary_, hFontBold_);
    setFont(hListView_, hFontUi_);
    setFont(hLblPath_, hFontUi_);

    struct ColDef { const wchar_t* title; int width; int fmt; };
    const ColDef cols[] = {
        { tr.colRank,     36,  LVCFMT_CENTER },
        { tr.colProcess,  185, LVCFMT_LEFT   },
        { tr.colPid,      80,  LVCFMT_RIGHT  },
        { tr.colReadSec,  98,  LVCFMT_RIGHT  },
        { tr.colWriteSec, 98,  LVCFMT_RIGHT  },
        { tr.colTotalSec, 108, LVCFMT_RIGHT  },
        { tr.colIopsSec,  84,  LVCFMT_RIGHT  },
    };
    for (int i = 0; i < static_cast<int>(std::size(cols)); ++i) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT | LVCF_WIDTH | LVCF_FMT;
        col.pszText = const_cast<LPWSTR>(cols[i].title);
        col.cx = Scale(cols[i].width);
        col.fmt = cols[i].fmt;
        ListView_InsertColumn(hListView_, i, &col);
    }
}

void DiskMonitorApp::ApplyLanguage() {
    const auto& tr = GetStrings(cfg_.language);
    SetWindowTextW(hwnd_, tr.windowTitle);
    SetWindowTextW(hBtnRealtime_, tr.btnRealtime);
    SetWindowTextW(hBtnDaily_, tr.btnDaily);
    SetWindowTextW(hChkPin_, tr.chkPin);
    SetWindowTextW(hBtnOpenSummary_, tr.btnOpenSummary);

    UpdateColumnHeaders();
    UpdateTrayIconAndTooltip();
    if (IsWindowVisible(hwnd_)) {
        RefreshListView();
    } else {
        UpdateSelectedPathStatus();
    }
}

void DiskMonitorApp::SetLanguage(Language lang) {
    cfg_.language = lang;
    cfg_.languageRaw = LanguageToConfigString(lang);
    SaveLanguageSetting(lang);
    if (logger_) {
        logger_->UpdateConfig(cfg_);
    }
    ApplyLanguage();
}

void DiskMonitorApp::LayoutControls(int width, int height) {
    int pad = Scale(8);
    int topH = Scale(28);
    int botH = Scale(22);

    int x = pad;
    int btnW = Scale(84);
    int chkW = Scale(84);
    int sumBtnW = Scale(82);

    MoveWindow(hBtnRealtime_, x, pad, btnW, topH, TRUE);
    x += btnW + Scale(6);
    MoveWindow(hBtnDaily_, x, pad, btnW, topH, TRUE);
    x += btnW + Scale(10);
    MoveWindow(hChkPin_, x, pad, chkW, topH, TRUE);
    x += chkW + Scale(6);
    MoveWindow(hBtnOpenSummary_, x, pad, sumBtnW, topH, TRUE);
    x += sumBtnW + Scale(8);

    int summaryW = std::max(Scale(120), width - x - pad);
    MoveWindow(hLblSummary_, x, pad, summaryW, topH, TRUE);

    int listTop = pad + topH + Scale(6);
    int listH = std::max(Scale(100), height - listTop - botH - pad * 2);
    MoveWindow(hListView_, pad, listTop, std::max(Scale(200), width - pad * 2), listH, TRUE);

    int botTop = listTop + listH + Scale(4);
    MoveWindow(hLblPath_, pad, botTop, std::max(Scale(200), width - pad * 2), botH, TRUE);
}

void DiskMonitorApp::AddTrayIcon() {
    const auto& tr = GetStrings(cfg_.language);
    nid_ = {};
    nid_.cbSize = sizeof(nid_);
    nid_.hWnd = hwnd_;
    nid_.uID = 1;
    nid_.uFlags = NIF_MESSAGE | NIF_ICON | NIF_TIP;
    nid_.uCallbackMessage = kWmTrayIcon;
    nid_.hIcon = hCurrentTrayIcon_;
    wcsncpy_s(nid_.szTip, tr.trayTipTitle, _TRUNCATE);
    trayAdded_ = (Shell_NotifyIconW(NIM_ADD, &nid_) == TRUE);
}

void DiskMonitorApp::RemoveTrayIcon() {
    if (trayAdded_) {
        Shell_NotifyIconW(NIM_DELETE, &nid_);
        trayAdded_ = false;
    }
}

void DiskMonitorApp::UpdateTrayIconAndTooltip() {
    if (!trayAdded_) return;

    double alertBps = cfg_.alertSpeedMBps * 1024.0 * 1024.0;
    bool hasAlert = false;
    for (const auto& p : lastSample_.realtime) {
        if (p.totalBytesPerSec >= alertBps || p.totalOpsPerSec >= cfg_.alertIops) {
            hasAlert = true;
            break;
        }
    }

    double totalSys = lastSample_.systemReadBytesPerSec + lastSample_.systemWriteBytesPerSec;
    HICON desiredIcon = hIconIdle_;
    if (hasAlert) {
        desiredIcon = hIconAlert_;
    } else if (totalSys >= 1024.0 * 1024.0) {
        desiredIcon = hIconActive_;
    }

    nid_.hIcon = desiredIcon;
    hCurrentTrayIcon_ = desiredIcon;

    const auto& tr = GetStrings(cfg_.language);
    wchar_t rwLine[128] = {};
    swprintf_s(rwLine, tr.trayTipReadWriteFmt,
        FormatSpeed(lastSample_.systemReadBytesPerSec).c_str(),
        FormatSpeed(lastSample_.systemWriteBytesPerSec).c_str());

    std::wstring tip = std::wstring(tr.trayTipTitle) + L"\n" + rwLine;
    if (!lastSample_.realtime.empty()) {
        const auto& top = lastSample_.realtime.front();
        wchar_t topLine[128] = {};
        swprintf_s(topLine, tr.trayTipTopFmt, top.name.c_str(), FormatSpeed(top.totalBytesPerSec).c_str());
        tip += L"\n";
        tip += topLine;
    }
    if (tip.size() >= 127) {
        tip.resize(126);
    }
    wcsncpy_s(nid_.szTip, tip.c_str(), _TRUNCATE);
    nid_.uFlags = NIF_ICON | NIF_TIP;
    Shell_NotifyIconW(NIM_MODIFY, &nid_);
}

void DiskMonitorApp::PositionPopupNearTray() {
    RECT workArea = {};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &workArea, 0);

    RECT winRc = {};
    GetWindowRect(hwnd_, &winRc);
    int w = winRc.right - winRc.left;
    int h = winRc.bottom - winRc.top;

    int margin = Scale(8);
    int x = workArea.right - w - margin;
    int y = workArea.bottom - h - margin;
    if (x < workArea.left) x = workArea.left;
    if (y < workArea.top) y = workArea.top;

    SetWindowPos(hwnd_, HWND_TOPMOST, x, y, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);
}

void DiskMonitorApp::ShowPopup() {
    PositionPopupNearTray();
    RefreshListView();
    ShowWindow(hwnd_, SW_SHOWNORMAL);
    SetForegroundWindow(hwnd_);
}

void DiskMonitorApp::HidePopup() {
    ShowWindow(hwnd_, SW_HIDE);
}

void DiskMonitorApp::TogglePopup() {
    if (IsWindowVisible(hwnd_)) {
        HidePopup();
    } else {
        ShowPopup();
    }
}

void DiskMonitorApp::ShowTrayContextMenu() {
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    const auto& tr = GetStrings(cfg_.language);

    AppendMenuW(hMenu, MF_STRING, kIdMenuShow,
        IsWindowVisible(hwnd_) ? tr.menuHideRanking : tr.menuShowRanking);
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, kIdMenuOpenSummary, tr.menuOpenSummary);
    AppendMenuW(hMenu, MF_STRING, kIdMenuOpenLog, tr.menuOpenEventLog);
    AppendMenuW(hMenu, MF_STRING, kIdMenuOpenLogDir, tr.menuOpenLogDir);
    AppendMenuW(hMenu, MF_STRING, kIdMenuOpenConfig, tr.menuOpenConfig);
    AppendMenuW(hMenu, MF_STRING, kIdMenuReloadCfg, tr.menuReloadConfig);
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);

    HMENU hLangMenu = CreatePopupMenu();
    if (hLangMenu) {
        AppendMenuW(hLangMenu, MF_STRING | (cfg_.language == Language::Chinese ? MF_CHECKED : MF_UNCHECKED),
            kIdMenuLangZh, tr.menuLangZh);
        AppendMenuW(hLangMenu, MF_STRING | (cfg_.language == Language::English ? MF_CHECKED : MF_UNCHECKED),
            kIdMenuLangEn, tr.menuLangEn);
        AppendMenuW(hMenu, MF_POPUP, reinterpret_cast<UINT_PTR>(hLangMenu), tr.menuLanguage);
    }

    UINT autoFlags = MF_STRING | (IsAutoStartEnabled() ? MF_CHECKED : MF_UNCHECKED);
    AppendMenuW(hMenu, autoFlags, kIdMenuAutoStart, tr.menuAutoStart);
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, kIdMenuExit, tr.menuExit);

    POINT pt = {};
    GetCursorPos(&pt);
    SetForegroundWindow(hwnd_);
    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, pt.x, pt.y, 0, hwnd_, nullptr);
    PostMessageW(hwnd_, WM_NULL, 0, 0);
    DestroyMenu(hMenu);
}

void DiskMonitorApp::ShowListContextMenu(int itemIndex, POINT screenPt) {
    if (itemIndex < 0) return;
    HMENU hMenu = CreatePopupMenu();
    if (!hMenu) return;

    const auto& tr = GetStrings(cfg_.language);
    AppendMenuW(hMenu, MF_STRING, kIdListOpenLoc, tr.listOpenLocation);
    AppendMenuW(hMenu, MF_STRING, kIdListCopyPath, tr.listCopyPath);
    AppendMenuW(hMenu, MF_SEPARATOR, 0, nullptr);
    AppendMenuW(hMenu, MF_STRING, kIdListWhitelist, tr.listAddWhitelist);

    TrackPopupMenu(hMenu, TPM_RIGHTBUTTON, screenPt.x, screenPt.y, 0, hwnd_, nullptr);
    DestroyMenu(hMenu);
}

void DiskMonitorApp::OnTimerTick() {
    lastSample_ = engine_.Sample();
    if (logger_) {
        bool rolledOver = logger_->OnSample(lastSample_, engine_);
        if (rolledOver) {
            engine_.ResetDailyStats();
        }
    }

    UpdateTrayIconAndTooltip();

    if (IsWindowVisible(hwnd_)) {
        RefreshListView();
    }
}

void DiskMonitorApp::UpdateColumnHeaders() {
    const auto& tr = GetStrings(cfg_.language);
    auto setColText = [&](int colIdx, const std::wstring& text) {
        LVCOLUMNW col = {};
        col.mask = LVCF_TEXT;
        col.pszText = const_cast<LPWSTR>(text.c_str());
        ListView_SetColumn(hListView_, colIdx, &col);
    };

    auto arrow = [&](SortColumn sc) -> std::wstring {
        return (sortCol_ == sc) ? L" ▼" : L"";
    };

    setColText(0, tr.colRank);
    setColText(1, tr.colProcess);

    if (viewMode_ == ViewMode::Realtime) {
        setColText(2, tr.colPid);
        setColText(3, std::wstring(tr.colReadSec) + arrow(SortColumn::Read));
        setColText(4, std::wstring(tr.colWriteSec) + arrow(SortColumn::Write));
        setColText(5, std::wstring(tr.colTotalSec) + arrow(SortColumn::Total));
        setColText(6, std::wstring(tr.colIopsSec) + arrow(SortColumn::Iops));
    } else {
        setColText(2, tr.colPeakSpeed);
        setColText(3, std::wstring(tr.colDailyRead) + arrow(SortColumn::Read));
        setColText(4, std::wstring(tr.colDailyWrite) + arrow(SortColumn::Write));
        setColText(5, std::wstring(tr.colDailyTotal) + arrow(SortColumn::Total));
        setColText(6, std::wstring(tr.colDailyIops) + arrow(SortColumn::Iops));
    }
}

void DiskMonitorApp::RefreshListView() {
    std::wstring selectedName;
    int selIdx = ListView_GetNextItem(hListView_, -1, LVNI_SELECTED);
    if (selIdx >= 0) {
        wchar_t buf[256] = {};
        ListView_GetItemText(hListView_, selIdx, 1, buf, 256);
        selectedName = buf;
    }

    const auto& tr = GetStrings(cfg_.language);
    wchar_t summaryBuf[256] = {};
    swprintf_s(summaryBuf, tr.lblSystemTotalFmt,
        FormatSpeed(lastSample_.systemReadBytesPerSec).c_str(),
        FormatSpeed(lastSample_.systemWriteBytesPerSec).c_str());
    SetWindowTextW(hLblSummary_, summaryBuf);

    SendMessageW(hListView_, WM_SETREDRAW, FALSE, 0);
    ListView_DeleteAllItems(hListView_);

    int newSelIdx = -1;
    int maxRows = cfg_.topDisplayCount;

    if (viewMode_ == ViewMode::Realtime) {
        auto rows = lastSample_.realtime;
        std::sort(rows.begin(), rows.end(), [&](const RealtimeProcessInfo& a, const RealtimeProcessInfo& b) {
            switch (sortCol_) {
                case SortColumn::Read:  return a.readBytesPerSec > b.readBytesPerSec;
                case SortColumn::Write: return a.writeBytesPerSec > b.writeBytesPerSec;
                case SortColumn::Iops:  return a.totalOpsPerSec > b.totalOpsPerSec;
                case SortColumn::Total:
                default:
                    if (a.totalBytesPerSec != b.totalBytesPerSec)
                        return a.totalBytesPerSec > b.totalBytesPerSec;
                    return a.totalOpsPerSec > b.totalOpsPerSec;
            }
        });

        if (static_cast<int>(rows.size()) > maxRows) {
            rows.resize(maxRows);
        }

        for (auto& r : rows) {
            if (r.fullPath.empty()) {
                r.fullPath = engine_.ResolveProcessPath(r.pid, r.createTime);
            }
        }
        lastSample_.realtime = rows;

        for (int i = 0; i < static_cast<int>(rows.size()); ++i) {
            const auto& r = rows[i];
            std::wstring rankStr = std::to_wstring(i + 1);
            std::wstring pidStr = std::to_wstring(r.pid);
            std::wstring rStr = FormatSpeed(r.readBytesPerSec);
            std::wstring wStr = FormatSpeed(r.writeBytesPerSec);
            std::wstring tStr = FormatSpeed(r.totalBytesPerSec);
            std::wstring opsStr = FormatOps(r.totalOpsPerSec);

            LVITEMW item = {};
            item.mask = LVIF_TEXT;
            item.iItem = i;
            item.pszText = const_cast<LPWSTR>(rankStr.c_str());
            ListView_InsertItem(hListView_, &item);

            ListView_SetItemText(hListView_, i, 1, const_cast<LPWSTR>(r.name.c_str()));
            ListView_SetItemText(hListView_, i, 2, const_cast<LPWSTR>(pidStr.c_str()));
            ListView_SetItemText(hListView_, i, 3, const_cast<LPWSTR>(rStr.c_str()));
            ListView_SetItemText(hListView_, i, 4, const_cast<LPWSTR>(wStr.c_str()));
            ListView_SetItemText(hListView_, i, 5, const_cast<LPWSTR>(tStr.c_str()));
            ListView_SetItemText(hListView_, i, 6, const_cast<LPWSTR>(opsStr.c_str()));

            if (!selectedName.empty() && r.name == selectedName && newSelIdx < 0) {
                newSelIdx = i;
            }
        }
    } else {
        lastDailyCache_ = engine_.GetDailyTop(static_cast<size_t>(maxRows));
        std::sort(lastDailyCache_.begin(), lastDailyCache_.end(), [&](const DailyProcessStat& a, const DailyProcessStat& b) {
            switch (sortCol_) {
                case SortColumn::Read:  return a.totalReadBytes > b.totalReadBytes;
                case SortColumn::Write: return a.totalWriteBytes > b.totalWriteBytes;
                case SortColumn::Iops:  return a.totalOps > b.totalOps;
                case SortColumn::Total:
                default:                return a.TotalBytes() > b.TotalBytes();
            }
        });

        for (int i = 0; i < static_cast<int>(lastDailyCache_.size()); ++i) {
            const auto& d = lastDailyCache_[i];
            std::wstring rankStr = std::to_wstring(i + 1);
            std::wstring peakStr = FormatSpeed(d.peakBytesPerSec);
            std::wstring rStr = FormatBytes(static_cast<double>(d.totalReadBytes));
            std::wstring wStr = FormatBytes(static_cast<double>(d.totalWriteBytes));
            std::wstring tStr = FormatBytes(static_cast<double>(d.TotalBytes()));
            std::wstring opsStr = FormatOps(static_cast<double>(d.totalOps));

            LVITEMW item = {};
            item.mask = LVIF_TEXT;
            item.iItem = i;
            item.pszText = const_cast<LPWSTR>(rankStr.c_str());
            ListView_InsertItem(hListView_, &item);

            ListView_SetItemText(hListView_, i, 1, const_cast<LPWSTR>(d.name.c_str()));
            ListView_SetItemText(hListView_, i, 2, const_cast<LPWSTR>(peakStr.c_str()));
            ListView_SetItemText(hListView_, i, 3, const_cast<LPWSTR>(rStr.c_str()));
            ListView_SetItemText(hListView_, i, 4, const_cast<LPWSTR>(wStr.c_str()));
            ListView_SetItemText(hListView_, i, 5, const_cast<LPWSTR>(tStr.c_str()));
            ListView_SetItemText(hListView_, i, 6, const_cast<LPWSTR>(opsStr.c_str()));

            if (!selectedName.empty() && d.name == selectedName && newSelIdx < 0) {
                newSelIdx = i;
            }
        }
    }

    if (newSelIdx >= 0) {
        ListView_SetItemState(hListView_, newSelIdx, LVIS_SELECTED | LVIS_FOCUSED, LVIS_SELECTED | LVIS_FOCUSED);
    }

    SendMessageW(hListView_, WM_SETREDRAW, TRUE, 0);
    InvalidateRect(hListView_, nullptr, FALSE);
    UpdateSelectedPathStatus();
}

void DiskMonitorApp::UpdateSelectedPathStatus() {
    const auto& tr = GetStrings(cfg_.language);
    int sel = ListView_GetNextItem(hListView_, -1, LVNI_SELECTED);
    std::wstring path;
    if (sel >= 0) {
        if (viewMode_ == ViewMode::Realtime && sel < static_cast<int>(lastSample_.realtime.size())) {
            path = lastSample_.realtime[sel].fullPath;
        } else if (viewMode_ == ViewMode::DailyTotal && sel < static_cast<int>(lastDailyCache_.size())) {
            path = lastDailyCache_[sel].fullPath;
        }
    }
    if (path.empty()) {
        SetWindowTextW(hLblPath_, tr.lblPathHint);
    } else {
        std::wstring msg = std::wstring(tr.lblPathPrefix) + path;
        SetWindowTextW(hLblPath_, msg.c_str());
    }
}

void DiskMonitorApp::SetViewMode(ViewMode mode) {
    viewMode_ = mode;
    SendMessageW(hBtnRealtime_, WM_SETFONT,
        reinterpret_cast<WPARAM>(mode == ViewMode::Realtime ? hFontBold_ : hFontUi_), TRUE);
    SendMessageW(hBtnDaily_, WM_SETFONT,
        reinterpret_cast<WPARAM>(mode == ViewMode::DailyTotal ? hFontBold_ : hFontUi_), TRUE);
    UpdateColumnHeaders();
    RefreshListView();
}

void DiskMonitorApp::OpenTodaySummary() {
    if (!logger_) return;
    std::wstring path = logger_->GetTodaySummaryPath(engine_);
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void DiskMonitorApp::OpenTodayLog() {
    if (!logger_) return;
    std::wstring path = logger_->GetTodayLogPath();
    ShellExecuteW(nullptr, L"open", path.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void DiskMonitorApp::OpenLogsFolder() {
    if (logger_) {
        logger_->Flush();
        logger_->WriteDailySummaryFile(engine_);
    }
    std::wstring dir = GetLogsDirectory();
    CreateDirectoryW(dir.c_str(), nullptr);
    ShellExecuteW(nullptr, L"open", dir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void DiskMonitorApp::OpenConfigFile() {
    std::wstring cfgPath = GetConfigPath();
    ShellExecuteW(nullptr, L"open", cfgPath.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
}

void DiskMonitorApp::ReloadConfig() {
    cfg_ = LoadOrCreateConfig();
    engine_.SetWhitelist(cfg_.whitelist);
    if (logger_) logger_->UpdateConfig(cfg_);
    KillTimer(hwnd_, kTimerPollId);
    SetTimer(hwnd_, kTimerPollId, static_cast<UINT>(cfg_.pollIntervalSec * 1000), nullptr);
    ApplyLanguage();
}

void DiskMonitorApp::OpenSelectedProcessLocation() {
    int sel = ListView_GetNextItem(hListView_, -1, LVNI_SELECTED);
    if (sel < 0) return;

    std::wstring path;
    if (viewMode_ == ViewMode::Realtime && sel < static_cast<int>(lastSample_.realtime.size())) {
        path = lastSample_.realtime[sel].fullPath;
    } else if (viewMode_ == ViewMode::DailyTotal && sel < static_cast<int>(lastDailyCache_.size())) {
        path = lastDailyCache_[sel].fullPath;
    }

    if (!path.empty()) {
        std::wstring param = L"/select,\"" + path + L"\"";
        ShellExecuteW(nullptr, L"open", L"explorer.exe", param.c_str(), nullptr, SW_SHOWNORMAL);
    }
}

void DiskMonitorApp::CopySelectedProcessPath() {
    int sel = ListView_GetNextItem(hListView_, -1, LVNI_SELECTED);
    if (sel < 0) return;

    std::wstring path;
    if (viewMode_ == ViewMode::Realtime && sel < static_cast<int>(lastSample_.realtime.size())) {
        path = lastSample_.realtime[sel].fullPath;
        if (path.empty()) path = lastSample_.realtime[sel].name;
    } else if (viewMode_ == ViewMode::DailyTotal && sel < static_cast<int>(lastDailyCache_.size())) {
        path = lastDailyCache_[sel].fullPath;
        if (path.empty()) path = lastDailyCache_[sel].name;
    }
    CopyTextToClipboard(hwnd_, path);
}

void DiskMonitorApp::WhitelistSelectedProcess() {
    int sel = ListView_GetNextItem(hListView_, -1, LVNI_SELECTED);
    if (sel < 0) return;

    std::wstring procName;
    if (viewMode_ == ViewMode::Realtime && sel < static_cast<int>(lastSample_.realtime.size())) {
        procName = lastSample_.realtime[sel].name;
    } else if (viewMode_ == ViewMode::DailyTotal && sel < static_cast<int>(lastDailyCache_.size())) {
        procName = lastDailyCache_[sel].name;
    }

    if (procName.empty()) return;
    AppendProcessToWhitelist(procName, cfg_);
    engine_.SetWhitelist(cfg_.whitelist);
    if (logger_) logger_->UpdateConfig(cfg_);

    // Remove immediately from cached realtime list too
    auto& rt = lastSample_.realtime;
    rt.erase(std::remove_if(rt.begin(), rt.end(), [&](const RealtimeProcessInfo& p) {
        return IsProcessWhitelisted(p.name, cfg_.whitelist);
    }), rt.end());

    UpdateTrayIconAndTooltip();
    RefreshListView();
}

LRESULT CALLBACK DiskMonitorApp::WndProcStatic(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    DiskMonitorApp* self = nullptr;
    if (msg == WM_NCCREATE) {
        auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
        self = static_cast<DiskMonitorApp*>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        self->hwnd_ = hwnd;
    } else {
        self = reinterpret_cast<DiskMonitorApp*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self) {
        return self->WndProc(hwnd, msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT DiskMonitorApp::WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    if (msg == taskbarCreatedMsg_ && taskbarCreatedMsg_ != 0) {
        AddTrayIcon();
        return 0;
    }
    if (msg == GetShowInstanceMessage()) {
        ShowPopup();
        return 0;
    }

    switch (msg) {
    case WM_TIMER:
        if (wParam == kTimerPollId) {
            OnTimerTick();
        }
        return 0;

    case WM_SIZE:
        if (wParam != SIZE_MINIMIZED) {
            LayoutControls(LOWORD(lParam), HIWORD(lParam));
        }
        return 0;

    case WM_GETMINMAXINFO: {
        auto* mmi = reinterpret_cast<MINMAXINFO*>(lParam);
        mmi->ptMinTrackSize.x = Scale(580);
        mmi->ptMinTrackSize.y = Scale(320);
        return 0;
    }

    case WM_ACTIVATE:
        if (LOWORD(wParam) == WA_INACTIVE && !pinned_) {
            HidePopup();
        }
        return 0;

    case WM_KEYDOWN:
        if (wParam == VK_ESCAPE) {
            HidePopup();
            return 0;
        }
        break;

    case WM_CLOSE:
        HidePopup();
        return 0;

    case WM_ENDSESSION:
        if (wParam && logger_) {
            logger_->OnShutdown(engine_);
        }
        return 0;

    case kWmTrayIcon:
        switch (LOWORD(lParam)) {
        case WM_LBUTTONUP:
            TogglePopup();
            break;
        case WM_RBUTTONUP:
        case WM_CONTEXTMENU:
            ShowTrayContextMenu();
            break;
        }
        return 0;

    case WM_COMMAND:
        switch (LOWORD(wParam)) {
        case kIdBtnRealtime:
            SetViewMode(ViewMode::Realtime);
            break;
        case kIdBtnDaily:
            SetViewMode(ViewMode::DailyTotal);
            break;
        case kIdChkPin:
            pinned_ = (SendMessageW(hChkPin_, BM_GETCHECK, 0, 0) == BST_CHECKED);
            break;
        case kIdBtnOpenSummary:
            OpenTodaySummary();
            break;
        case kIdMenuShow:
            TogglePopup();
            break;
        case kIdMenuOpenSummary:
            OpenTodaySummary();
            break;
        case kIdMenuOpenLog:
            OpenTodayLog();
            break;
        case kIdMenuOpenLogDir:
            OpenLogsFolder();
            break;
        case kIdMenuOpenConfig:
            OpenConfigFile();
            break;
        case kIdMenuReloadCfg:
            ReloadConfig();
            break;
        case kIdMenuLangZh:
            SetLanguage(Language::Chinese);
            break;
        case kIdMenuLangEn:
            SetLanguage(Language::English);
            break;
        case kIdMenuAutoStart:
            SetAutoStartEnabled(!IsAutoStartEnabled());
            break;
        case kIdMenuExit:
            KillTimer(hwnd_, kTimerPollId);
            RemoveTrayIcon();
            DestroyWindow(hwnd_);
            break;
        case kIdListOpenLoc:
            OpenSelectedProcessLocation();
            break;
        case kIdListCopyPath:
            CopySelectedProcessPath();
            break;
        case kIdListWhitelist:
            WhitelistSelectedProcess();
            break;
        }
        return 0;

    case WM_NOTIFY: {
        auto* nm = reinterpret_cast<NMHDR*>(lParam);
        if (nm && nm->idFrom == kIdListView) {
            if (nm->code == LVN_COLUMNCLICK) {
                auto* lv = reinterpret_cast<NMLISTVIEW*>(lParam);
                switch (lv->iSubItem) {
                    case 3: sortCol_ = SortColumn::Read;  break;
                    case 4: sortCol_ = SortColumn::Write; break;
                    case 5: sortCol_ = SortColumn::Total; break;
                    case 6: sortCol_ = SortColumn::Iops;  break;
                    default: break;
                }
                UpdateColumnHeaders();
                RefreshListView();
            } else if (nm->code == LVN_ITEMCHANGED) {
                UpdateSelectedPathStatus();
            } else if (nm->code == NM_RCLICK) {
                auto* act = reinterpret_cast<NMITEMACTIVATE*>(lParam);
                if (act->iItem >= 0) {
                    POINT pt = {};
                    GetCursorPos(&pt);
                    ShowListContextMenu(act->iItem, pt);
                }
            }
        }
        return 0;
    }

    case WM_DESTROY:
        PostQuitMessage(0);
        return 0;
    }

    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

int DiskMonitorApp::RunMessageLoop() {
    MSG msg = {};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        TranslateMessage(&msg);
        DispatchMessageW(&msg);
    }
    return static_cast<int>(msg.wParam);
}
