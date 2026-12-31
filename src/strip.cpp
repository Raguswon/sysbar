// 工作列上的那一小塊，和可以拖到任何地方的浮動小視窗。兩個用同一套排版。
#include "app.h"

static const unsigned HUE[2][ITEMS] = {  // 彩色模式：淺色工作列、深色工作列
    {0x0B6BCB, 0x0B6BCB, 0xB8590B, 0x0E7A0D, 0xB3261E, 0x0E7A0D, 0x7A3EB1, 0x9A5B00, 0xB3261E, 0x00706B, 0xB3261E, 0x0B6BCB},
    {0x7CC4FF, 0x7CC4FF, 0xF7A35C, 0x8FE388, 0xFF9E94, 0x8FE388, 0xD3A8FF, 0xFFD479, 0xFF9E94, 0x6FE3DB, 0xFF9E94, 0x7CC4FF}};

Cell cellOf(int i, const Now& n) {
  auto pct = [](float v) { return fmt(L"%.0f%%", v); };
  auto deg = [](float v) { return std::isnan(v) ? str(L"—") : fmt(L"%.0f°C", v); };
  auto lev = [](float v, float a, float b) { return std::isnan(v) ? 0 : v >= b ? 2 : v >= a ? 1 : 0; };
  Cell c{i, cf.text[i], L"", L"100%", 0};
  str fast = cf.bits ? L"88.8 Mb/s" : L"88.8 MB/s";
  switch (i) {
    case NET: c.value = speedText(n.up + n.down), c.widest = fast; break;
    case DOWN: c.value = speedText(n.down), c.widest = fast; break;
    case UP: c.value = speedText(n.up), c.widest = fast; break;
    case CPU: c.value = pct(n.cpu); break;
    case CPUT: c.value = deg(n.cput), c.widest = L"100°C", c.level = lev(n.cput, 85, 95); break;
    case CPUF: c.value = std::isnan(n.ghz) ? L"—" : fmt(L"%.2f GHz", n.ghz), c.widest = L"8.88 GHz"; break;
    case MEM: c.value = pct(n.mem), c.level = lev(n.mem, 85, 93); break;
    case GPU: c.value = pct(n.gload()); break;
    case GPUT: c.value = deg(n.gtemp()), c.widest = L"100°C", c.level = lev(n.gtemp(), 82, 88); break;
    case DISK: c.value = pct(n.dbusy()); break;
    case DISKT: c.value = deg(n.dtemp()), c.widest = L"100°C", c.level = lev(n.dtemp(), 65, 75); break;
    case TODAY: c.value = sizeText(n.day.all()), c.widest = L"88.8 GB"; break;
  }
  return c;
}

// ───────── 排版 ─────────
struct Plan { struct Spot { Cell c; Rc label, value; }; std::vector<Spot> spots; float w = 0, h = 0, size = 12; int weight = 400; };
static Plan plan(const Now& n, float h) {
  Plan p;
  p.h = h, p.size = float(cf.font) * 96 / 72, p.weight = cf.bold ? 700 : 400;
  std::vector<Cell> all;
  for (int i : cf.order) if (cf.on[i]) all.push_back(cellOf(i, n));
  float x = 9, row = cf.rows == 2 ? std::min(h / 2, p.size * 1.5f) : h, top = (h - row * float(cf.rows)) / 2;
  for (size_t i = 0; i < all.size(); i += size_t(cf.rows)) {
    size_t e = std::min(all.size(), i + size_t(cf.rows));
    float a = 0, b = 0;
    for (size_t k = i; k < e; k++) {
      if (!cf.label && !all[k].label.empty()) a = std::max(a, textWidth(all[k].label, p.size, p.weight));
      b = std::max(b, std::max(textWidth(all[k].widest, p.size, p.weight), textWidth(all[k].value, p.size, p.weight)));
    }
    a = std::ceil(a), b = std::ceil(b) + 1;
    float gap = a > 0 ? 8.f : 0.f, y = e - i == 1 && cf.rows == 2 ? (h - row) / 2 : top;
    for (size_t k = i; k < e; k++, y += row) p.spots.push_back({all[k], {x, y, a + 2, row}, {x + a + gap, y, b, row}});
    x += a + gap + b + 14;
  }
  p.w = all.empty() ? 0 : x - 14 + 9;
  return p;
}
static void paint(const Plan& p, bool dark) {
  Color base = cf.color == 1 || cf.color != 2 && dark ? rgb(0xFFFFFF) : rgb(0x1A1A1A);
  for (auto& s : p.spots) {
    Color c = cf.color == 3 ? rgb(HUE[dark][s.c.item]) : base;
    Color v = s.c.level == 2 ? rgb(dark ? 0xFF7B72 : 0xC42B1C) : s.c.level == 1 ? rgb(dark ? 0xFFB454 : 0x9A5B00) : c;
    if (!cf.label && !s.c.label.empty()) text(s.label, s.c.label, p.size, cf.color == 3 ? c : fade(c, .85f), LEFT, p.weight);
    text(s.value, s.c.value, p.size, v, RIGHT, p.weight);
  }
}
static str sign(const Plan& p) {
  str o = fmt(L"%.1f|%.1f|%.1f|%d|", p.w, p.h, p.size, p.weight);
  for (auto& s : p.spots) o += s.c.label + L":" + s.c.value + fmt(L"%d|", s.c.level);
  return o;
}

// ───────── 視窗 ─────────
struct Win {
  bool bar;           // 在工作列上，還是浮動的
  HWND h = nullptr;
  Canvas c;
  str last;
  bool over = false, down = false, moved = false;
  POINT at{};
  float s = 1;
};
static Win win[2] = {{true}, {false}};

static bool theirs(HWND c, DWORD shell) {  // 別的程式也放在工作列上的東西
  DWORD pid = 0;
  GetWindowThreadProcessId(c, &pid);
  return pid != shell && pid != GetCurrentProcessId() && IsWindowVisible(c);
}
static void place(Win& w, HWND bar, int pw, int ph) {
  RECT b, t{};
  GetWindowRect(bar, &b);
  HWND tray = FindWindowExW(bar, nullptr, L"TrayNotifyWnd", nullptr);
  if (tray) GetWindowRect(tray, &t);
  int bw = b.right - b.left, bh = b.bottom - b.top, gap = int(4 * w.s), edge = tray ? int(t.left - b.left) : bw, x;
  auto adv = [](const wchar_t* k, DWORD d) { DWORD v = d, n = sizeof v; RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Advanced", k, RRF_RT_REG_DWORD, nullptr, &v, &n); return v; };
  bool left = cf.left && adv(L"TaskbarAl", 1);  // 圖示靠左時左邊沒有空位，一樣放右邊
  if (left) x = adv(L"TaskbarDa", 1) ? int(160 * w.s) : int(8 * w.s); else x = edge - pw - gap;
  DWORD shell = 0;
  GetWindowThreadProcessId(bar, &shell);
  for (int n = 0; n < 4; n++) {  // 有別的小工具就往旁邊讓
    bool hit = false;
    for (HWND c = GetWindow(bar, GW_CHILD); c; c = GetWindow(c, GW_HWNDNEXT)) {
      if (!theirs(c, shell)) continue;
      RECT r;
      GetWindowRect(c, &r);
      int l = r.left - b.left, e = r.right - b.left;
      if (e - l < 8 || e <= x || l >= x + pw) continue;
      x = left ? e + gap : l - pw - gap, hit = true;
    }
    if (!hit) break;
  }
  x = std::clamp(x + int(float(left ? cf.shift : -cf.shift) * w.s), 0, std::max(0, bw - pw));
  int y = (bh - ph) / 2;
  RECT now;
  GetWindowRect(w.h, &now);
  MapWindowPoints(nullptr, bar, reinterpret_cast<POINT*>(&now), 2);
  bool top = true;
  for (HWND c = GetWindow(w.h, GW_HWNDPREV); c && top; c = GetWindow(c, GW_HWNDPREV)) {  // 被蓋住才往上移；沒碰到的不要跟人家搶
    RECT r, hit;
    if (IsWindowVisible(c) && GetWindowRect(c, &r)) MapWindowPoints(nullptr, bar, reinterpret_cast<POINT*>(&r), 2), top = !IntersectRect(&hit, &r, &now);
  }
  if (!top || now.left != x || now.top != y || now.right - now.left != pw || now.bottom - now.top != ph)
    SetWindowPos(w.h, HWND_TOP, x, y, pw, ph, SWP_NOACTIVATE | (IsWindowVisible(w.h) ? 0 : SWP_SHOWWINDOW));
}
static void show(Win& w, bool force) {
  if (!w.h) return;
  HWND bar = w.bar ? GetParent(w.h) : nullptr;
  w.s = float(GetDpiForWindow(w.bar ? bar : w.h)) / 96;
  float high = 40;
  if (w.bar) {
    RECT b;
    GetWindowRect(bar, &b);
    high = std::min(40.f, float(b.bottom - b.top) / w.s);
  } else high = cf.rows == 2 ? float(cf.font) * 96 / 72 * 3 + 12 : float(cf.font) * 96 / 72 * 1.5f + 12;
  Plan p = plan(senseNow(), high);
  if (p.w < 1) { ShowWindow(w.h, SW_HIDE); return; }
  int pw = int(std::ceil(p.w * w.s)), ph = int(std::lround(p.h * w.s));
  bool dark = w.bar ? darkBar() : themeApp().dark;
  if (w.bar) place(w, bar, pw, ph);
  str now = sign(p) + fmt(L"%d%d%d%d%d", w.over, w.down, dark, pw, cf.color * 2 + cf.label);
  if (!force && now == w.last) return;
  w.last = now;
  w.c.fit(pw, ph);
  drawBegin(w.c, w.s, w.bar ? rgb(0, .006f) : rgb(0, 0));  // 幾乎透明但不是全透明，滑鼠才點得到
  Rc all{0, 0, p.w, p.h};
  if (!w.bar) fill(all, dark ? rgb(0x202020, .92f) : rgb(0xF9F9F9, .95f), 8), frame(all, dark ? rgb(0xFFFFFF, .12f) : rgb(0, .12f), 8);
  if (w.over) fill(all, dark ? rgb(0xFFFFFF, w.down ? .05f : .08f) : rgb(w.bar ? 0xFFFFFF : 0, w.bar ? (w.down ? .4f : .6f) : .05f), w.bar ? 4.f : 8.f);
  paint(p, dark);
  drawEnd();
  SIZE sz{pw, ph};
  POINT zero{};
  BLENDFUNCTION bf{AC_SRC_OVER, 0, 255, AC_SRC_ALPHA};
  UpdateLayeredWindow(w.h, nullptr, nullptr, &sz, w.c.dc, &zero, 0, &bf, ULW_ALPHA);
  if (!w.bar && !IsWindowVisible(w.h)) ShowWindow(w.h, SW_SHOWNOACTIVATE);
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
  Win& w = win[GetWindowLongPtrW(h, GWLP_USERDATA)];
  switch (m) {
    case WM_MOUSEMOVE:
      if (!w.over) {
        w.over = true;
        TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
        TrackMouseEvent(&t);
        show(w, false);
      }
      if (!w.bar && w.down) {
        POINT p;
        GetCursorPos(&p);
        if (!w.moved && std::abs(p.x - w.at.x) + std::abs(p.y - w.at.y) > 5) w.moved = true;
        if (w.moved) {
          RECT r;
          GetWindowRect(h, &r);
          SetWindowPos(h, nullptr, r.left + p.x - w.at.x, r.top + p.y - w.at.y, 0, 0, SWP_NOSIZE | SWP_NOZORDER | SWP_NOACTIVATE);
          w.at = p;
        }
      }
      return 0;
    case WM_MOUSELEAVE: w.over = w.down = false; show(w, false); return 0;
    case WM_LBUTTONDOWN:
      w.down = true, w.moved = false;
      GetCursorPos(&w.at);
      if (!w.bar) SetCapture(h);
      show(w, false);
      return 0;
    case WM_LBUTTONUP: {
      bool click = w.down && !w.moved;
      if (!w.bar) ReleaseCapture();
      if (w.moved) {
        RECT r;
        GetWindowRect(h, &r);
        cf.fx = r.left, cf.fy = r.top;
        confSave();
      }
      w.down = w.moved = false;
      show(w, false);
      if (click) act(A_PANEL);
      return 0;
    }
    case WM_LBUTTONDBLCLK: if (cf.click2) panelShut(), act(A_TASKS); return 0;
    case WM_RBUTTONUP: act(A_MENU); return 0;
    case WM_MBUTTONUP: if (cf.middle) act(A_CLEAN); return 0;
    case WM_MOUSEACTIVATE: return MA_NOACTIVATE;
    case WM_SETCURSOR: SetCursor(LoadCursorW(nullptr, IDC_ARROW)); return TRUE;
    case WM_NCDESTROY: w.h = nullptr, w.last.clear(); break;
  }
  return DefWindowProcW(h, m, a, b);
}

static void open(Win& w) {
  static ATOM cls = [] {
    WNDCLASSEXW c{sizeof c, CS_DBLCLKS, proc, 0, 0, g_inst, nullptr, nullptr, nullptr, nullptr, L"sysbar.strip", nullptr};
    return RegisterClassExW(&c);
  }();
  (void)cls;
  if (w.bar) {
    HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
    if (!bar) return;
    w.h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE, L"sysbar.strip", APP, WS_CHILD, 0, 0, 10, 10, bar, nullptr, g_inst, nullptr);
  } else {
    POINT p{cf.fx, cf.fy};
    if (cf.fx == -1 || !MonitorFromPoint(p, MONITOR_DEFAULTTONULL)) {
      RECT r;
      SystemParametersInfoW(SPI_GETWORKAREA, 0, &r, 0);
      p = {r.right - 260, r.bottom - 90};
    }
    w.h = CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | (cf.fpass ? WS_EX_TRANSPARENT : 0), L"sysbar.strip", APP, WS_POPUP, p.x, p.y, 10, 10, nullptr, nullptr, g_inst, nullptr);
  }
  if (w.h) SetWindowLongPtrW(w.h, GWLP_USERDATA, w.bar ? 0 : 1);
}

void stripSync() {
  if (g_shots) return;
  for (Win& w : win) {
    bool want = w.bar ? cf.strip : cf.floating;
    if (w.h && !IsWindow(w.h)) w.h = nullptr, w.last.clear();
    if (w.h && !want) DestroyWindow(w.h);
    if (!w.h && want) open(w);
    if (w.h && !w.bar) {
      LONG_PTR x = GetWindowLongPtrW(w.h, GWL_EXSTYLE), y = cf.fpass ? x | WS_EX_TRANSPARENT : x & ~LONG_PTR(WS_EX_TRANSPARENT);
      if (x != y) SetWindowLongPtrW(w.h, GWL_EXSTYLE, y);
    }
    show(w, true);
  }
}
void stripPaint() {
  for (Win& w : win) {
    bool want = w.bar ? cf.strip : cf.floating;
    if (want && (!w.h || !IsWindow(w.h))) w.h = nullptr, w.last.clear(), open(w);  // 檔案總管重開過
    if (!w.bar && w.h && busyFull()) { ShowWindow(w.h, SW_HIDE), w.last.clear(); continue; }  // 全螢幕時不擋畫面
    show(w, false);
  }
}
void stripDrop() { for (Win& w : win) if (w.h && IsWindow(w.h)) DestroyWindow(w.h); }
RECT stripRect() {
  RECT r{};
  for (Win& w : win) if (w.h && w.over && GetWindowRect(w.h, &r)) return r;
  for (Win& w : win) if (w.h && IsWindowVisible(w.h) && GetWindowRect(w.h, &r)) return r;
  return r;
}

void stripShot(const str& dir, const Now& n) {  // 各種排法各輸出一張，檢查用
  Conf keep = cf;
  struct Try { const wchar_t* name; std::vector<int> items; int rows, color, label; bool dark, hover; };
  std::vector<Try> all = {{L"1", {NET, CPUT}, 2, 0, 0, true, false}, {L"2", {NET, CPUT}, 2, 0, 0, true, true}, {L"3", {DOWN, UP, CPU, MEM, CPUT, GPUT}, 2, 3, 0, true, false},
                          {L"4", {DOWN, UP, CPU, MEM, GPU, TODAY, CPUF}, 2, 0, 0, false, false}, {L"5", {NET, CPU, CPUT, MEM}, 1, 0, 0, true, false}, {L"6", {CPU, MEM, CPUT, GPUT}, 2, 0, 1, true, false}};
  for (auto& t : all) {
    for (int& x : cf.on) x = 0;
    for (size_t i = 0; i < t.items.size(); i++) cf.on[t.items[i]] = 1;
    int at = 0;
    for (int i : t.items) cf.order[at++] = i;
    for (int i = 0; i < ITEMS; i++) if (!cf.on[i]) cf.order[at++] = i;
    cf.rows = t.rows, cf.color = t.color, cf.label = t.label;
    Plan p = plan(n, 40);
    Canvas c;
    float s = 2.5f;
    c.fit(int(p.w * s), int(p.h * s));
    drawBegin(c, s, t.dark ? rgb(0x1C1C1C) : rgb(0xEEEEEE));
    if (t.hover) fill({0, 0, p.w, p.h}, rgb(0xFFFFFF, .08f), 4);
    paint(p, t.dark);
    drawEnd();
    savePng(c, dir + L"\\strip" + t.name + L".png");
  }
  cf = keep;
}
