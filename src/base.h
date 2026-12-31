// sysbar：在工作列上看電腦狀態，順便清理記憶體。
#pragma once
#ifndef UNICODE
#define UNICODE
#define _UNICODE
#endif
#define NOMINMAX
#define WINVER 0x0A00
#define _WIN32_WINNT 0x0A00
#define NTDDI_VERSION 0x0A000006
#include <winsock2.h>
#include <windows.h>
#include <windowsx.h>
#include <shellapi.h>
#include <shlobj.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <functional>
#include <map>
#include <string>
#include <vector>

using str = std::wstring;
using u64 = uint64_t;

inline constexpr wchar_t APP[] = L"sysbar", VER[] = L"1.1";

str fmt(const wchar_t* f, ...);
str wide(const std::string& s);
std::string utf8(const str& s);
str known(REFKNOWNFOLDERID id);
bool readFile(const str& path, std::string& out);
bool writeFile(const str& path, const std::string& text);  // 先寫到旁邊再換過去，不會寫到一半壞掉
bool elevated();
str sizeText(u64 bytes);             // 1.2 GB
str speedText(double bytesPerSec);   // 依設定用 MB/s 或 Mb/s

// 程式有系統管理員權限時，讀寫使用者資料夾先換成一般權限，別的程式就沒辦法借它去改系統檔案。
struct AsUser { AsUser(); ~AsUser(); bool on = false; };

// ───────── 可以放上工作列的項目 ─────────
enum Item { NET, DOWN, UP, CPU, CPUT, CPUF, MEM, GPU, GPUT, DISK, DISKT, TODAY, ITEMS };
struct ItemInfo { const wchar_t *key, *name, *label; };
extern const ItemInfo ITEM[ITEMS];

// ───────── 清理記憶體時可以清的地方 ─────────
enum : int { C_WORK = 1, C_FILE = 2, C_LOW = 4, C_REG = 8, C_MERGE = 16, C_STANDBY = 32, C_MODIFIED = 64, C_VOLUME = 128,
             C_NORMAL = C_WORK | C_FILE | C_LOW | C_REG | C_MERGE };

// ───────── 設定 ─────────
struct Conf {
  int strip = 1, rows = 2, font = 9, bold = 0, color = 0, left = 0, shift = 0, bits = 0, label = 0;  // color：0 自動 1 白 2 黑 3 彩色；label：0 文字 1 不顯示
  int floating = 0, fx = -1, fy = -1, fpass = 0;
  int tray = 0;  // 0 記憶體數字 1 圖示 2 不要
  int every = 1, click2 = 1;  // click2：連點兩下開工作管理員
  int clean = C_NORMAL, autoOn = 0, autoAt = 85, timeOn = 0, timeMin = 60, polite = 1, tell = 0, hotkey = 0, middle = 1;
  int aMem = 0, aMemAt = 90, aCpu = 0, aCpuAt = 95, aGpu = 0, aGpuAt = 88, aDay = 0, aDayAt = 50;
  int order[ITEMS], on[ITEMS];
  str text[ITEMS];
  str adapter;  // 空的 = 自動
  int logon = 0, admin = 0, nag = 1;  // nag：面板上還要不要提醒打開自動啟動
  str home;     // 設定自動啟動時，程式放在哪裡
  Conf();
};
extern Conf cf;
bool confLoad();  // 沒有設定檔時傳回 false
void confSave();
str dataDir();
str testTag();    // 測試時各用各的資料夾，才能同時跑；平常是空的
int importOld();  // 帶入 TrafficMonitor、Mem Reduct 的設定和流量紀錄；傳回帶進幾天的流量

// ───────── 流量紀錄 ─────────
struct Day { u64 up = 0, down = 0; u64 all() const { return up + down; } };
void daysLoad();
void daysSave(bool force = false);
void dayAdd(u64 up, u64 down);
Day dayToday();
std::map<int, Day> daysAll();  // 20270101 → 用量
int today();

// ───────── 目前的數值 ─────────
struct GpuNow { str name; float load = 0, temp = NAN; bool main = false; };
struct DiskNow { int no = 0; float busy = 0, temp = NAN; double rd = 0, wr = 0; };
struct Now {
  double up = 0, down = 0;
  float cpu = 0, cput = NAN, ghz = NAN, mem = 0;
  u64 used = 0, total = 0, cache = 0, cused = 0, climit = 0;
  std::vector<GpuNow> gpu;
  std::vector<DiskNow> disk;
  Day day;
  float gload() const, gtemp() const, dbusy() const, dtemp() const;
};
enum { H_DOWN, H_UP, H_CPU, H_MEM, H_GPU, H_DISK, HISTS };
inline constexpr int HN = 60;
struct Series { float v[HISTS][HN] = {}; };
void senseStart(HWND to);
void senseStop();
void senseWake();                         // 設定改了，馬上重讀
void senseLook(bool open, bool asleep);   // 面板開著要讀全部；螢幕鎖住就放慢
Now senseNow();
Series senseSeries();
std::vector<std::pair<str, str>> adapters();  // 識別碼、名稱
str senseReport();                        // 直接讀一次，寫成文字
void senseAsk();                          // 請正在跑的執行緒把目前狀況寫進 report.txt

// ───────── 清理記憶體 ─────────
struct Cleaned { u64 before = 0, after = 0; DWORD ms = 0; int failed = 0; bool full = false; u64 freed() const { return before > after ? before - after : 0; } };
Cleaned cleanNow(int mask);
bool busyFull();  // 有全螢幕的遊戲、影片或簡報
bool trayOk();    // 右下角的圖示放上去了沒

// ───────── 開機自動啟動 ─────────
str selfPath();
bool bootLogon(), bootAdmin();             // 登入時自動開、用系統管理員權限開
str bootSet(bool logon, bool admin);       // 需要時會跳權限視窗；傳回空的代表成功
int bootTask(const str& how, const str& sid);
bool bootStart();                          // 用系統管理員權限再開一份自己
void bootLock();

inline constexpr UINT WM_SAMPLE = WM_APP + 1, WM_TRAY = WM_APP + 2, WM_CLEANED = WM_APP + 3, WM_RUN = WM_APP + 4, WM_BOOT = WM_APP + 5;
