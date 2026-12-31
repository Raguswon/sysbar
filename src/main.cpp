#include "app.h"
#include <wtsapi32.h>
#include <cstdio>
#include <deque>
#include <thread>

HWND g_main = nullptr;
HINSTANCE g_inst = nullptr;
bool g_shots = false;
void senseFake(const Now& n, const Series& s);

static UINT msgShow, msgQuit, msgBar, msgClean, msgAsk;
static std::deque<std::function<void()>> queue;
static std::atomic<bool> busy{false};
static Cleaned last;
static ULONGLONG doneAt = 0, tryAt = 0, bornAt = 0;
static bool byAuto = false, locked = false, dark = false, welcome = false;
static std::atomic<bool> asking{false};
static str askText;
static ULONGLONG askAt = 0;
static HANDLE one = nullptr;  // 只開一份

void later(std::function<void()> f) { queue.push_back(std::move(f)); PostMessageW(g_main, WM_RUN, 0, 0); }
bool cleaning() { return busy; }
str cleanedText() {
  if (!doneAt || GetTickCount64() - doneAt > 15000) return L"";
  if (last.freed() < (32 << 20)) return L"已經很乾淨了，沒什麼可以清的";
  return L"清出 " + sizeText(last.freed()) + fmt(L"（%.1f 秒）", std::max(.1, last.ms / 1000.0));
}
static void clean(bool automatic) {
  if (busy.exchange(true)) return;
  byAuto = automatic, tryAt = GetTickCount64();
  std::thread([m = cf.clean] { PostMessageW(g_main, WM_CLEANED, 0, LPARAM(new Cleaned(cleanNow(m)))); }).detach();
  panelPaint(), prefPaint();
}
bool booting() { return asking; }
str bootText() { return askAt && GetTickCount64() - askAt < 20000 ? askText : str(); }
void boot(bool logon, bool admin) {
  if (asking.exchange(true)) return;
  std::thread([=] {
    CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    PostMessageW(g_main, WM_BOOT, WPARAM(logon | admin << 1), LPARAM(new str(bootSet(logon, admin))));
    CoUninitialize();
  }).detach();
  panelPaint(), prefPaint();
}
static HANDLE solo() { return CreateMutexW(nullptr, TRUE, (L"Local\\sysbar" + testTag()).c_str()); }
static bool other() {  // 另一份真的起來了沒
  DWORD pid;
  for (HWND w = nullptr; (w = FindWindowExW(nullptr, w, L"sysbar.main", nullptr));) if (GetWindowThreadProcessId(w, &pid) && pid != GetCurrentProcessId()) return true;
  return false;
}
static bool handed = false;
static bool restart() {  // 換成系統管理員權限的那一份；看到它起來了才放手
  ReleaseMutex(one), CloseHandle(one);
  if (bootStart()) for (int i = 0; i < 60; i++, Sleep(100)) if (other()) return handed = true;
  one = solo();
  return false;
}
static void hotkey() {
  UnregisterHotKey(g_main, 1);
  if (cf.hotkey) RegisterHotKey(g_main, 1, (cf.hotkey & 0x200 ? MOD_CONTROL : 0) | (cf.hotkey & 0x100 ? MOD_ALT : 0) | (cf.hotkey & 0x400 ? MOD_SHIFT : 0) | (cf.hotkey & 0x800 ? MOD_WIN : 0) | MOD_NOREPEAT, cf.hotkey & 255);
}
void changed() {
  static int tray = -1;
  SetTimer(g_main, 2, 500, nullptr);  // 連續按的時候最後才存檔
  senseWake(), stripSync(), hotkey();
  if (tray != cf.tray) tray = cf.tray, trayAdd();
  prefPaint(), panelPaint();
}
void lookSync() { senseLook(panelIsOpen() || prefItems(), locked); }
static void menu() {
  HMENU m = CreatePopupMenu();
  AppendMenuW(m, busy ? MF_GRAYED : 0, A_CLEAN, L"清理記憶體");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, 0, A_TRAFFIC, L"流量紀錄");
  AppendMenuW(m, 0, A_PREF, L"設定");
  AppendMenuW(m, 0, A_TASKS, L"工作管理員");
  AppendMenuW(m, MF_SEPARATOR, 0, nullptr);
  AppendMenuW(m, 0, A_QUIT, L"結束");
  POINT p;
  GetCursorPos(&p);
  SetForegroundWindow(g_main);
  int k = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON | TPM_BOTTOMALIGN, p.x, p.y, 0, g_main, nullptr);
  DestroyMenu(m);
  if (k) act(k);
}
void act(int what) {
  switch (what) {
    case A_PANEL: later(panelToggle); break;
    case A_CLEAN: clean(false); break;
    case A_TASKS: later([] {
      panelShut();
      wchar_t d[MAX_PATH];
      GetSystemDirectoryW(d, MAX_PATH);
      ShellExecuteW(nullptr, nullptr, (str(d) + L"\\Taskmgr.exe").c_str(), nullptr, d, SW_SHOWNORMAL);
    }); break;
    case A_PREF: later([] { panelShut(), prefOpen(0); }); break;
    case A_TRAFFIC: later([] { panelShut(), prefOpen(3); }); break;
    case A_MENU: later(menu); break;
    case A_QUIT: later([] { DestroyWindow(g_main); }); break;
    case A_BOOT: boot(true, true); break;
  }
}

static void watch(const Now& n) {  // 自動清理和提醒
  ULONGLONG t = GetTickCount64();
  static int high = 0;
  high = cf.autoOn && n.mem >= float(cf.autoAt) ? high + 1 : 0;
  bool over = high >= 5 && (!tryAt || t - tryAt > 600000), due = cf.timeOn && t - std::max(tryAt, bornAt) >= ULONGLONG(cf.timeMin) * 60000;
  if ((over || due) && !busy && !(cf.polite && busyFull())) clean(true);

  static struct { int hits; ULONGLONG at; } al[3];
  auto alarm = [&](int i, int on, bool hot, const wchar_t* a, const str& b) {
    al[i].hits = on && hot ? al[i].hits + 1 : 0;
    if (al[i].hits < 3 || al[i].at && t - al[i].at < 600000) return;
    al[i].at = t, trayTell(a, b);
  };
  alarm(0, cf.aMem, n.mem >= float(cf.aMemAt), L"記憶體快用完了", fmt(L"用了 %.0f%%，還剩 %ls。", n.mem, sizeText(n.total - n.used).c_str()));
  alarm(1, cf.aCpu, n.cput >= float(cf.aCpuAt), L"CPU 太熱", fmt(L"現在 %.0f°C。", n.cput));
  alarm(2, cf.aGpu, n.gtemp() >= float(cf.aGpuAt), L"顯示卡太熱", fmt(L"現在 %.0f°C。", n.gtemp()));
  static int told = 0;
  if (cf.aDay && told != today() && n.day.all() >= u64(cf.aDayAt) << 30) told = today(), trayTell(L"今天流量超過設定了", L"已經用了 " + sizeText(n.day.all()) + L"。");
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
  if (m == msgBar) { stripSync(), trayAdd(); return 0; }  // 檔案總管重開了
  if (m == msgShow) { panelOpen(); return 0; }
  if (m == msgQuit) { DestroyWindow(h); return 0; }
  if (m == msgClean) { clean(false); return 0; }
  if (m == msgAsk) { senseAsk(); return 0; }
  switch (m) {
    case WM_SAMPLE: {
      static int seen = 0;
      if (++seen == 2 && welcome) panelOpen();
      if (!locked) stripPaint(), trayUpdate(), panelPaint(), prefPaint();
      daysSave();
      watch(senseNow());
      return 0;
    }
    case WM_RUN:
      while (!queue.empty()) { auto f = std::move(queue.front()); queue.pop_front(); f(); }
      return 0;
    case WM_CLEANED: {
      auto* c = reinterpret_cast<Cleaned*>(b);
      last = *c, doneAt = GetTickCount64(), busy = false;
      writeFile(dataDir() + L"\\clean.txt", utf8(fmt(L"%ls -> %ls，%lu 毫秒，%d 項沒成功（%ls）\n", sizeText(c->before).c_str(), sizeText(c->after).c_str(), c->ms, c->failed, c->full ? L"完整" : L"一般權限")));
      delete c;
      senseWake(), panelPaint(), prefPaint();
      if (cf.tell) trayTell(byAuto ? L"自動清理了記憶體" : L"記憶體清好了", cleanedText());
      return 0;
    }
    case WM_BOOT: {
      auto* s = reinterpret_cast<str*>(b);
      askText = *s, askAt = GetTickCount64(), asking = false;
      delete s;
      if (askText.empty()) cf.logon = a & 1, cf.admin = a >> 1 & 1, cf.home = selfPath(), confSave(), daysSave(true);
      if (askText.empty() && cf.admin && !elevated()) {
        if (restart()) { DestroyWindow(h); return 0; }
        askText = L"設定好了，下次開機會自動打開。只是現在沒辦法馬上換過去。";
      }
      panelPaint(), prefPaint();
      return 0;
    }
    case WM_TRAY:
      switch (LOWORD(b)) {
        case NIN_SELECT:
        case NIN_KEYSELECT: act(A_PANEL); break;
        case WM_CONTEXTMENU: act(A_MENU); break;
        case WM_MBUTTONUP: if (cf.middle) act(A_CLEAN); break;
      }
      return 0;
    case WM_HOTKEY: clean(false); return 0;
    case WM_TIMER:
      KillTimer(h, a);
      if (a == 2) confSave();
      if (a == 3 && cf.tray == 2) trayDrop();
      return 0;
    case WM_SETTINGCHANGE:
    case WM_DWMCOLORIZATIONCOLORCHANGED:
    case WM_DISPLAYCHANGE:
      if (dark != darkBar() || m == WM_DISPLAYCHANGE) dark = darkBar(), stripSync(), trayUpdate();
      panelPaint(), prefPaint();
      return 0;
    case WM_WTSSESSION_CHANGE:
      if (a == WTS_SESSION_LOCK || a == WTS_SESSION_UNLOCK) locked = a == WTS_SESSION_LOCK, lookSync();
      return 0;
    case WM_POWERBROADCAST:
      if (a == PBT_POWERSETTINGCHANGE) {
        bool off = !reinterpret_cast<POWERBROADCAST_SETTING*>(b)->Data[0];  // 螢幕關了就放慢
        if (off != locked) locked = off, lookSync();
      }
      return TRUE;
    case WM_ENDSESSION: if (a) confSave(), daysSave(true); return 0;
    case WM_DESTROY:
      panelShut(), stripDrop(), trayDrop();
      PostQuitMessage(0);
      return 0;
  }
  return DefWindowProcW(h, m, a, b);
}

static void out(const str& s, const wchar_t* file) {
  std::string t = utf8(s);
  if (file) { HANDLE f = CreateFileW(file, GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); DWORD n; if (f != INVALID_HANDLE_VALUE) WriteFile(f, t.data(), DWORD(t.size()), &n, nullptr), CloseHandle(f); return; }
  HANDLE o = GetStdHandle(STD_OUTPUT_HANDLE);
  if (!o || o == INVALID_HANDLE_VALUE) AttachConsole(ATTACH_PARENT_PROCESS), o = GetStdHandle(STD_OUTPUT_HANDLE);
  DWORD n;
  WriteFile(o, t.data(), DWORD(t.size()), &n, nullptr);
}
static void shots(const str& dir) {  // 把每個畫面存成圖片，不開視窗；數字是假的
  g_shots = true;
  Now n;
  n.up = 42000, n.down = 1.31e6, n.cpu = 17, n.cput = 58, n.ghz = 3.42f, n.total = 25451216896ull, n.used = u64(double(n.total) * .62), n.mem = 62;
  n.cache = 5400000000ull, n.cused = 24100000000ull, n.climit = 33500000000ull, n.day = {97000000, 1180000000};
  n.gpu = {{L"NVIDIA GeForce RTX 3050 Laptop GPU", 24, 51, true}, {L"Intel(R) UHD Graphics", 6, NAN, false}};
  n.disk = {{0, 4, 41, 1200000, 380000}};
  Series s;
  for (int i = 0; i < HN; i++) {
    double x = i / 6.0;
    s.v[H_DOWN][i] = float(4e5 + 9e5 * std::pow(std::sin(x) * .5 + .5, 3)), s.v[H_UP][i] = float(4e4 + 9e4 * (std::sin(x * 1.7) * .5 + .5));
    s.v[H_CPU][i] = float(18 + 12 * std::sin(x * 1.3)), s.v[H_MEM][i] = 62, s.v[H_GPU][i] = float(22 + 18 * std::sin(x * .8)), s.v[H_DISK][i] = float(i % 11 == 0 ? 40 : 4);
  }
  senseFake(n, s);
  stripShot(dir, n), trayShot(dir), panelShot(dir), prefShot(dir);
}

static LONG WINAPI crash(EXCEPTION_POINTERS* e) {  // 當掉時留一行紀錄，方便找原因
  std::string s = utf8(fmt(L"%d %08lX +%llx\n", today(), e->ExceptionRecord->ExceptionCode, u64(e->ExceptionRecord->ExceptionAddress) - u64(GetModuleHandleW(nullptr))));
  writeFile(dataDir() + L"\\crash.txt", s);
  return EXCEPTION_EXECUTE_HANDLER;
}

int WINAPI WinMain(HINSTANCE inst, HINSTANCE, LPSTR, int) {
  SetDefaultDllDirectories(LOAD_LIBRARY_SEARCH_SYSTEM32);
  g_inst = inst;
  int n;
  wchar_t** v = CommandLineToArgvW(GetCommandLineW(), &n);
  str cmd = n > 1 ? v[1] : L"";
  if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
  msgShow = RegisterWindowMessageW(L"sysbar.show"), msgQuit = RegisterWindowMessageW(L"sysbar.quit"), msgBar = RegisterWindowMessageW(L"TaskbarCreated"), msgClean = RegisterWindowMessageW(L"sysbar.clean"), msgAsk = RegisterWindowMessageW(L"sysbar.report");

  if (cmd == L"--boot") return n > 2 ? bootTask(v[2], n > 3 ? v[3] : L"") : 1;
  HWND alive = FindWindowW(L"sysbar.main", nullptr);
  if (cmd == L"--report") {  // 已經開著就請它自己寫（它的權限可能比較高），不然直接讀一次
    str f = dataDir() + L"\\report.txt";
    std::string t;
    if (!alive) { confLoad(); out(senseReport(), nullptr); return 0; }
    DeleteFileW(f.c_str()), PostMessageW(alive, msgAsk, 0, 0);
    for (int i = 0; i < 40 && !readFile(f, t); i++) Sleep(100);
    out(wide(t), nullptr);
    return t.empty();
  }
  if (cmd == L"--clean" && alive) return !PostMessageW(alive, msgClean, 0, 0);
  if (cmd == L"--clean") {
    confLoad();
    Cleaned c = cleanNow(cf.clean);
    out(fmt(L"%ls -> %ls，清出 %ls，%lu 毫秒，%d 項沒成功（%ls）\n", sizeText(c.before).c_str(), sizeText(c.after).c_str(), sizeText(c.freed()).c_str(), c.ms, c.failed, c.full ? L"完整" : L"一般權限"), nullptr);
    return 0;
  }
  if (cmd == L"--quit") { if (HWND w = FindWindowW(L"sysbar.main", nullptr)) PostMessageW(w, msgQuit, 0, 0); return 0; }
  if (!drawInit()) return 1;
  if (cmd == L"--shots" && n > 2) { confLoad(), daysLoad(); shots(v[2]); return 0; }
  if (cmd.rfind(L"--", 0) == 0 && cmd != L"--panel" && cmd != L"--plain" && cmd != L"--task") return 2;  // 打錯的參數就什麼都不做，不要當成一般開啟

  one = solo();
  if (GetLastError() == ERROR_ALREADY_EXISTS || !one) {  // 已經開著：把面板叫出來就好
    for (int i = 0; i < 20; i++, Sleep(100)) if (HWND w = FindWindowW(L"sysbar.main", nullptr)) {
      DWORD pid;
      GetWindowThreadProcessId(w, &pid);
      AllowSetForegroundWindow(pid);
      PostMessageW(w, msgShow, 0, 0);
      break;
    }
    return 0;
  }
  bool had = confLoad();
  if (bootAdmin() && !elevated() && cmd != L"--plain" && cmd != L"--task" && restart()) return 0;  // --task：已經是排程開起來的了
  bootLock();
  SetUnhandledExceptionFilter(crash);
  if (HMODULE ux = LoadLibraryExW(L"uxtheme.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32))  // 右鍵選單跟著系統深淺
    if (auto f = reinterpret_cast<int(WINAPI*)(int)>(reinterpret_cast<void*>(GetProcAddress(ux, MAKEINTRESOURCEA(135))))) f(1);

  daysLoad();
  if (!had) importOld(), confSave(), daysSave(true);
  WNDCLASSEXW c{sizeof c, 0, proc, 0, 0, inst, nullptr, nullptr, nullptr, nullptr, L"sysbar.main", nullptr};
  RegisterClassExW(&c);
  g_main = CreateWindowExW(WS_EX_TOOLWINDOW, L"sysbar.main", APP, WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, inst, nullptr);
  if (!g_main) return 1;
  for (UINT m : {msgShow, msgBar, msgClean, msgAsk, WM_TRAY}) ChangeWindowMessageFilterEx(g_main, m, MSGFLT_ALLOW, nullptr);  // 權限比較高時，也要收得到檔案總管的通知
  WTSRegisterSessionNotification(g_main, NOTIFY_FOR_THIS_SESSION);
  RegisterPowerSettingNotification(g_main, &GUID_CONSOLE_DISPLAY_STATE, DEVICE_NOTIFY_WINDOW_HANDLE);
  bornAt = GetTickCount64(), dark = darkBar();
  senseStart(g_main);
  stripSync(), trayAdd(), hotkey();
  welcome = !had || cmd == L"--panel";  // 第一次開：直接把面板打開，才知道程式在哪裡

  MSG m;
  while (GetMessageW(&m, nullptr, 0, 0) > 0) TranslateMessage(&m), DispatchMessageW(&m);
  senseStop();
  if (!handed) confSave(), daysSave(true);  // 已經交給另一份了就別再寫，免得蓋掉它的
  return 0;
}
