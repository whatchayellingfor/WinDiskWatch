# WinDiskWatch

**版本：** `0.1` · **协议：** [GPL-3.0](LICENSE) · **语言：** [English](README.md) | **简体中文**

一款轻量级、纯原生 Win32 的 Windows 后台托盘监控工具，用于实时监控所有应用程序的磁盘读写活动，帮助你快速揪出偷偷扫盘的流氓程序或异常 I/O 进程，同时将自身 CPU 与内存占用降到最低。

> **说明：** 本项目由 **Gemini**（Google DeepMind）生成。

---

## 核心特性

- **极低系统占用**：纯原生 C++20 / Win32 API 静态编译，无 .NET / Electron / WebView 运行时依赖。单个绿色可执行文件（约 310 KB），私有内存占用仅约 2~3 MB，进程优先级设为 `BELOW_NORMAL`，不影响游戏或前台软件运行。
- **托盘点击即看排行**：
  - **左键点击托盘图标**：在任务栏右下角弹出实时排行窗口。
  - 一键切换 **实时排行**（`读取/秒`、`写入/秒`、`总计/秒`、`IOPS/秒`）与 **今日累计**（按进程名合并统计当日读写总量与峰值速率，即使流氓程序扫盘 20 秒就退出也会被记录）。
  - **托盘状态灯**：绿色（空闲）、蓝色（正常活跃）、红色（高读写或高 IOPS 告警）；鼠标悬停即可查看当前最高读写进程。
  - **快捷排查**：点击列标题排序、勾选 **置顶常驻** 固定窗口；右键任意进程可 **打开文件所在位置**、**复制程序完整路径** 或 **加入白名单**。
- **进程白名单过滤**：可在 `config.ini` 中配置 `Whitelist`（逗号分隔、不区分大小写、支持 `*` 通配符）排除浏览器、下载软件等常用程序，也可在弹窗中直接右键进程一键加白。
- **每日汇总 + 事件日志双记录**：
  - `logs\disk_summary_YYYY-MM-DD.log`：按进程名汇总当日读取、写入、总计、峰值速率与累计 IOPS，按总读写量降序排列，清爽直观，定期自动刷新。
  - `logs\disk_io_YYYY-MM-DD.log`：按时间记录超过速度/IOPS 阈值的 `[高读写]` 告警事件（含 PID 与完整路径）以及定时汇总。
  - 全部采用 UTF-8 带 BOM 编码（记事本直接打开无乱码），内存缓冲延迟落盘，跨零点自动切分并按天数清理旧日志。
- **中/英文双语支持**：支持 `auto` / `zh` / `en`，可在托盘右键菜单 **语言 / Language** 中即时切换。
- **开机自启动**：托盘右键菜单一键开关（写入 `HKCU\...\Run`）。

---

## 简要实现原理

1. **单次内核调用采样（`monitor.cpp`）**
   - 动态加载 `ntdll.dll` 的 `NtQuerySystemInformation(SystemProcessInformation)`，复用同一块内存缓冲区，一次系统调用即可获取全部进程（包括系统服务与高权限进程）的 `ReadTransferCount`、`WriteTransferCount`、`ReadOperationCount`、`WriteOperationCount`，无需管理员权限，也无需逐进程调用 `OpenProcess`。
   - 以 `(PID, CreateTime)` 区分进程生命周期防止 PID 复用导致的差值异常，并以小写进程名聚合当日累计统计。
2. **延迟路径解析**
   - 仅当进程产生显著读写或进入展示榜单时，才通过 `OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION)` 与 `QueryFullProcessImageNameW` 获取一次完整路径并缓存，避免无谓开销。
3. **缓冲日志与每日汇总（`logger.cpp`）**
   - 高读写告警内置按进程冷却时间防止刷屏，先在内存中缓冲再定期批量落盘，避免监控工具自身频繁写盘。
   - 独立维护 `disk_summary_YYYY-MM-DD.log` 汇总文件，定期、跨天、退出及点击查看时自动刷新。
4. **原生 Win32 托盘与弹窗（`ui.cpp`）**
   - 使用 `Shell_NotifyIconW` 搭配内存动态绘制的 32×32 ARGB 状态图标，支持 Per-Monitor DPI 缩放，列表采用双缓冲 `SysListView32`（`LVS_EX_DOUBLEBUFFER`）实现无闪烁刷新。

---

## 配置文件 (`config.ini`)

首次运行会在同目录自动生成 `config.ini`：

```ini
[General]
; 语言：auto, zh, en（默认 auto 跟随系统）
Language=auto

[Monitor]
PollIntervalSec=2        ; 采样间隔（秒，1 - 60）
AlertSpeedMBps=5.0       ; 高读写告警阈值（MB/s，读+写总计）
AlertIops=500            ; 高 IOPS 告警阈值（次/秒，专抓高频小文件扫盘）
AlertCooldownSec=60      ; 同一进程重复告警冷却时间（秒）
SummaryIntervalMin=60    ; 定时写入当日累计榜单间隔（分钟）
LogRetentionDays=30      ; 日志保留天数（0 表示永久保留）
TopDisplayCount=25       ; 排行窗口显示的最大进程数

[Filter]
; 进程白名单（逗号分隔，不区分大小写，支持 * 通配符）
Whitelist=chrome.exe,msedge.exe,firefox.exe,qbittorrent.exe,Thunder*.exe
```

---

## 从源码编译

需要 **Visual Studio 2022**（安装“使用 C++ 的桌面开发” x64 工具链）：

```bat
build.bat
```

编译完成后在项目根目录生成 `WinDiskWatch.exe`，双击即可常驻系统托盘运行。

---

## 开源协议

本项目采用 **GNU General Public License v3.0 (GPL-3.0)** 协议开源，详见 [LICENSE](LICENSE)。
