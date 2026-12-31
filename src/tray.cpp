// 右下角的圖示：直接畫出記憶體百分比。
#include "app.h"

static NOTIFYICONDATAW nd{};
static HICON shown = nullptr;
static str last;
static std::atomic<bool> added{false};  // 檔案總管收下了沒：剛開機時它很忙，可能要多試幾次
bool trayOk() { return added; }

static HICON toIcon(Canvas& c) {
  auto* p = static_cast<BYTE*>(c.px);
  for (int i = 0; i < c.w * c.h; i++, p += 4) if (p[3]) for (int k = 0; k < 3; k++) p[k] = BYTE(std::min(255, p[k] * 255 / p[3]));  // 圖示要的是沒有乘過透明度的顏色
  HBITMAP mask = CreateBitmap(c.w, c.h, 1, 1, nullptr);
  ICONINFO i{TRUE, 0, 0, mask, c.bm};
  HICON h = CreateIconIndirect(&i);
  DeleteObject(mask);
  return h;
}
static void digits(Canvas& c, int px, int v, Color col) {
  c.fit(px, px);
  drawBegin(c, 1, rgb(0, 0));
  float s = float(px) * (v > 99 ? .62f : .86f);
  text({-8, -1, float(px) + 16, float(px)}, std::to_wstring(v), s, col, MID, 600);
  drawEnd();
}
static Color tone(float v) {
  bool d = darkBar();
  return v >= 93 ? rgb(d ? 0xFF7B72 : 0xC42B1C) : v >= 85 ? rgb(d ? 0xFFB454 : 0x9A5B00) : d ? rgb(0xFFFFFF) : rgb(0x1A1A1A);
}
HICON appIcon(int px) { return HICON(LoadImageW(g_inst, MAKEINTRESOURCEW(1), IMAGE_ICON, px, px, 0)); }

static void set(DWORD how) {
  Now n = senseNow();
  HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
  int px = GetSystemMetricsForDpi(SM_CXSMICON, bar ? GetDpiForWindow(bar) : 96), v = int(std::lround(n.mem));
  str now = cf.tray ? L"icon" : fmt(L"%d %d %d", v, darkBar(), px);
  nd.uFlags = NIF_TIP | NIF_SHOWTIP | NIF_MESSAGE;
  HICON old = nullptr;
  if (now != last || how == NIM_ADD) {
    Canvas c;
    HICON h;
    if (cf.tray) h = appIcon(px); else digits(c, px, v, tone(n.mem)), h = toIcon(c);
    nd.hIcon = h, nd.uFlags |= NIF_ICON, old = shown, shown = h, last = now;
  } else if (how == NIM_MODIFY && !(nd.uFlags & NIF_ICON)) {
    static ULONGLONG t = 0;  // 只有說明文字變了：不用每秒都通知檔案總管
    if (GetTickCount64() - t < 5000) return;
    t = GetTickCount64();
  }
  str tip = fmt(L"記憶體 %.0f%%（%ls / %ls）\nCPU %.0f%%%ls\n↓ %ls　↑ %ls", n.mem, sizeText(n.used).c_str(), sizeText(n.total).c_str(), n.cpu,
                std::isnan(n.cput) ? L"" : fmt(L"　%.0f°C", n.cput).c_str(), speedText(n.down).c_str(), speedText(n.up).c_str());
  wcsncpy(nd.szTip, tip.c_str(), 127);
  bool ok = Shell_NotifyIconW(how, &nd);
  if (how == NIM_ADD) added = ok;
  if (old) DestroyIcon(old);
}
void trayAdd() {
  if (g_shots) return;
  trayDrop();
  if (cf.tray == 2) return;
  nd = {sizeof nd};
  nd.hWnd = g_main, nd.uID = 1, nd.uCallbackMessage = WM_TRAY;
  set(NIM_ADD);
  nd.uVersion = NOTIFYICON_VERSION_4;
  Shell_NotifyIconW(NIM_SETVERSION, &nd);
}
void trayUpdate() {
  if (!nd.hWnd) return;
  if (added) set(NIM_MODIFY); else trayAdd();
}
void trayDrop() {
  if (nd.hWnd) Shell_NotifyIconW(NIM_DELETE, &nd);
  if (shown) DestroyIcon(shown);
  shown = nullptr, nd = {}, last.clear(), added = false;
}
void trayTell(const str& title, const str& body) {
  bool temp = !nd.hWnd;  // 沒開圖示時先借一個，不然通知出不來
  if (temp) { int k = cf.tray; cf.tray = 1, trayAdd(), cf.tray = k; }
  NOTIFYICONDATAW n = nd;
  n.uFlags = NIF_INFO, n.dwInfoFlags = NIIF_USER | NIIF_NOSOUND | NIIF_RESPECT_QUIET_TIME;
  wcsncpy(n.szInfoTitle, title.c_str(), 63), wcsncpy(n.szInfo, body.c_str(), 255);
  Shell_NotifyIconW(NIM_MODIFY, &n);
  if (temp) SetTimer(g_main, 3, 15000, nullptr);
}
void trayShot(const str& dir) {
  int v[] = {7, 42, 62, 88, 95, 100};
  Canvas all;
  all.fit(6 * 40, 40);
  for (int px : {20, 32}) {
    Canvas c;
    drawBegin(all, 1, rgb(0x1C1C1C));
    drawEnd();
    for (int i = 0; i < 6; i++) {
      digits(c, px, v[i], tone(float(v[i])));
      BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
      AlphaBlend(all.dc, i * 40 + (40 - px) / 2, (40 - px) / 2, px, px, c.dc, 0, 0, px, px, bf);
    }
    savePng(all, dir + fmt(L"\\tray%d.png", px));
  }
}
