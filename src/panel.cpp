// 點工作列那一塊時跳出來的面板：網路、記憶體、處理器、顯示卡、硬碟。
#include "app.h"
#include <dwmapi.h>

static HWND wnd = nullptr;
static Canvas cv;
static Ui ui;
static float sc = 1;
static ULONGLONG shutAt = 0;
static constexpr float W = 380, PAD = 14;

static void graph(Rc r, const float* v, float top, Color c, bool area) {
  std::vector<D2D1_POINT_2F> p;
  for (int i = 0; i < HN; i++) p.push_back({r.x + r.w * float(i) / (HN - 1), r.b() - 1 - (r.h - 2) * std::clamp(top > 0 ? v[i] / top : 0, 0.f, 1.f)});
  if (area) {
    auto q = p;
    q.push_back({r.r(), r.b()}), q.push_back({r.x, r.b()});
    poly(q, fade(c, .16f), true);
  }
  poly(p, c, false, 1.6f);
}
static Color level(const Theme& t, float v, float a, float b) { return v >= b ? t.bad : v >= a ? t.warn : t.acc; }

static float draw(const Now& n, const Series& s) {  // 傳回需要的高度
  Theme& t = ui.t;
  float y = PAD, x = PAD, w = W - 2 * PAD;
  auto card = [&](float h) { Rc r{x, y, w, h}; fill(r, t.card, 8); frame(r, t.edge, 8); y += h + 8; return r; };

  // 網路
  Rc c = card(136);
  text({c.x + 14, c.y + 10, 100, 20}, L"網路", 13, t.dim);
  text({c.x + 114, c.y + 10, c.w - 128, 20}, L"今天 " + sizeText(n.day.all()), 13, t.dim, RIGHT);
  float half = (c.w - 28) / 2;
  text({c.x + 14, c.y + 32, 20, 28}, L"↓", 17, t.acc, LEFT, 700), text({c.x + 34, c.y + 32, half - 22, 28}, speedText(n.down), 19, t.text, LEFT, 600);
  text({c.x + 14 + half, c.y + 32, 20, 28}, L"↑", 17, t.up, LEFT, 700), text({c.x + 34 + half, c.y + 32, half - 22, 28}, speedText(n.up), 19, t.text, LEFT, 600);
  float top = 20 * 1024;  // 幾乎沒流量時不要把雜訊放大成高山
  for (int i = 0; i < HN; i++) top = std::max({top, s.v[H_DOWN][i], s.v[H_UP][i]});
  Rc g{c.x + 14, c.y + 70, c.w - 28, 52};
  stroke(g.x, g.b(), g.r(), g.b(), t.edge);
  graph(g, s.v[H_DOWN], top * 1.1f, t.acc, true);
  graph(g, s.v[H_UP], top * 1.1f, t.up, false);

  // 記憶體
  c = card(116);
  text({c.x + 14, c.y + 10, 200, 20}, L"記憶體", 13, t.dim);
  text({c.x + 14, c.y + 30, 80, 34}, fmt(L"%.0f%%", n.mem), 26, t.text, LEFT, 600);
  text({c.x + 92, c.y + 34, c.w - 92 - 112, 28}, sizeText(n.used) + L" / " + sizeText(n.total), 13, t.text);
  if (ui.button({c.r() - 14 - 92, c.y + 30, 92, 32}, cleaning() ? L"清理中…" : L"清理", 1, !cleaning())) act(A_CLEAN);
  Rc bar{c.x + 14, c.y + 73, c.w - 28, 6};
  fill(bar, t.field, 3);
  if (n.total) {
    fill({bar.x, bar.y, bar.w * std::min(1.f, float(double(n.used + std::min(n.cache, n.total - n.used)) / double(n.total))), bar.h}, fade(t.acc, .3f), 3);
    fill({bar.x, bar.y, bar.w * n.mem / 100, bar.h}, level(t, n.mem, 85, 93), 3);
  }
  str done = cleanedText();
  if (!done.empty()) text({c.x + 14, c.y + 86, c.w - 28, 20}, done, 12.5f, t.acc, LEFT, 600);
  else text({c.x + 14, c.y + 86, c.w - 28, 20}, L"快取 " + sizeText(n.cache) + L"　虛擬記憶體 " + sizeText(n.cused) + L" / " + sizeText(n.climit), 12, t.dim);

  // 處理器、顯示卡、硬碟
  struct Row { str name, sub; float v, temp, warm, hot; const float* line; bool main; };
  std::vector<Row> rows = {{L"CPU", std::isnan(n.ghz) ? L"" : fmt(L"%.2f GHz", n.ghz), n.cpu, n.cput, 85, 95, s.v[H_CPU], true}};
  for (size_t i = 0; i < n.gpu.size() && i < 2; i++) {
    str nm = n.gpu[i].name;
    for (const wchar_t* cut : {L"NVIDIA ", L"GeForce ", L"(R)", L"(TM)", L" Laptop GPU", L" Graphics", L"AMD "}) for (size_t k; (k = nm.find(cut)) != nm.npos;) nm.erase(k, wcslen(cut));
    rows.push_back({i ? L"內建顯示" : L"顯示卡", nm, n.gpu[i].load, n.gpu[i].temp, 82, 88, i ? nullptr : s.v[H_GPU], !i});
  }
  double rd = 0, wr = 0;
  for (auto& d : n.disk) rd += d.rd, wr += d.wr;
  rows.push_back({L"硬碟", L"讀 " + sizeText(u64(rd)) + L"/s　寫 " + sizeText(u64(wr)) + L"/s", n.dbusy(), n.dtemp(), 65, 75, s.v[H_DISK], true});
  c = card(float(rows.size()) * 44 + 12);
  for (size_t i = 0; i < rows.size(); i++) {
    auto& r = rows[i];
    float ry = c.y + 6 + float(i) * 44;
    if (i) stroke(c.x + 14, ry, c.r() - 14, ry, t.edge);
    text({c.x + 14, ry + 3, 150, 20}, r.name, 13.5f, t.text, LEFT, 600);
    text({c.x + 14, ry + 21, 158, 18}, r.sub, 11.5f, t.dim);
    if (r.line) graph({c.x + 176, ry + 11, 62, 22}, r.line, 100, t.acc, true);
    text({c.x + 240, ry, 50, 44}, fmt(L"%.0f%%", r.v), 14, t.text, RIGHT, 600);
    bool none = std::isnan(r.temp);
    text({c.x + 290, ry, c.w - 304, 44}, none ? L"—" : fmt(L"%.0f°C", r.temp), 14, none ? t.dim : r.temp >= r.hot ? t.bad : r.temp >= r.warm ? t.warn : t.text, RIGHT);
  }

  if (!elevated() && cf.nag) {
    c = card(112);
    str why = bootText();
    text({c.x + 14, c.y + 10, c.w - 28, 22}, L"開機自動啟動", 13.5f, t.text, LEFT, 600);
    text({c.x + 14, c.y + 31, c.w - 28, 38}, why.empty() ? L"順便用系統管理員權限執行，才看得到 CPU 溫度，\n記憶體也清得更乾淨。Windows 只會問這一次。" : why, 12.5f, why.empty() ? t.dim : t.warn, LEFT, 400, true);
    if (ui.button({c.x + 14, c.y + 72, 100, 30}, booting() ? L"等你同意…" : L"打開", 1, !booting())) act(A_BOOT);
    if (ui.button({c.x + 122, c.y + 72, 76, 30}, L"不用了", 2)) cf.nag = 0, changed();
  }

  float bw = (w - 16) / 3;
  if (ui.button({x, y, bw, 32}, L"流量紀錄")) act(A_TRAFFIC);
  if (ui.button({x + bw + 8, y, bw, 32}, L"設定")) act(A_PREF);
  if (ui.button({x + 2 * bw + 16, y, bw, 32}, L"工作管理員")) act(A_TASKS);
  return y + 32 + PAD;
}

static float render(HWND h) {
  ui.t = themeApp();
  drawBegin(cv, sc, ui.t.bg);
  ui.start();
  float need = draw(senseNow(), senseSeries());
  ui.finish();
  drawEnd();
  if (ui.any && h) InvalidateRect(h, nullptr, FALSE);
  return need;
}

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
  auto redraw = [&] { InvalidateRect(h, nullptr, FALSE); };
  switch (m) {
    case WM_PAINT: {
      PAINTSTRUCT p;
      HDC dc = BeginPaint(h, &p);
      float need = render(h);
      if (int high = int(std::ceil(need * sc)); high != cv.h) {  // 多出一張顯示卡之類的：往上長，下緣不動
        RECT r;
        GetWindowRect(h, &r);
        EndPaint(h, &p);
        cv.fit(cv.w, high);
        SetWindowPos(h, nullptr, r.left, r.bottom - high, cv.w, high, SWP_NOZORDER | SWP_NOACTIVATE | SWP_NOCOPYBITS);
        redraw();  // 視窗移動過，要用新的位置重畫
        return 0;
      }
      BitBlt(dc, 0, 0, cv.w, cv.h, cv.dc, 0, 0, SRCCOPY);
      EndPaint(h, &p);
      return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_MOUSEMOVE: {
      ui.mx = float(GET_X_LPARAM(b)) / sc, ui.my = float(GET_Y_LPARAM(b)) / sc;
      TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
      TrackMouseEvent(&t);
      if (ui.moved()) redraw();
      return 0;
    }
    case WM_MOUSELEAVE: ui.mx = ui.my = -1e6f; if (ui.moved()) redraw(); return 0;
    case WM_LBUTTONDOWN:
    case WM_LBUTTONUP:  // 馬上重畫，按得再快也不會漏掉
      ui.mx = float(GET_X_LPARAM(b)) / sc, ui.my = float(GET_Y_LPARAM(b)) / sc;
      if (m == WM_LBUTTONDOWN) ui.down = ui.hit = true, SetCapture(h); else ui.down = false, ui.up = true, ReleaseCapture();
      redraw(), UpdateWindow(h);
      return 0;
    case WM_KEYDOWN:
      if (a == VK_ESCAPE) { panelShut(); return 0; }
      ui.key = int(a);
      redraw();
      return 0;
    case WM_ACTIVATE: if (LOWORD(a) == WA_INACTIVE) panelShut(); return 0;
    case WM_CLOSE: panelShut(); return 0;
    case WM_NCDESTROY: wnd = nullptr; cv.drop(); break;
  }
  return DefWindowProcW(h, m, a, b);
}

bool panelIsOpen() { return wnd != nullptr; }
void panelPaint() { if (wnd) InvalidateRect(wnd, nullptr, FALSE); }
void panelShut() {
  if (!wnd) return;
  shutAt = GetTickCount64();
  HWND h = wnd;
  wnd = nullptr;
  DestroyWindow(h);
  lookSync();
}
void panelToggle() {
  if (wnd) return panelShut();
  if (GetTickCount64() - shutAt > 250) panelOpen();  // 點工作列時面板已經先關掉了，這一下就是要關它
}
void panelOpen() {
  if (wnd) return;
  static ATOM cls = [] {
    WNDCLASSEXW c{sizeof c, 0, proc, 0, 0, g_inst, nullptr, LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"sysbar.panel", nullptr};
    return RegisterClassExW(&c);
  }();
  (void)cls;
  RECT at = stripRect();
  POINT mid{(at.left + at.right) / 2, (at.top + at.bottom) / 2};
  if (at.right <= at.left) GetCursorPos(&mid);
  MONITORINFO mi{sizeof mi};
  GetMonitorInfoW(MonitorFromPoint(mid, MONITOR_DEFAULTTONEAREST), &mi);
  RECT wk = mi.rcWork;
  wnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_TOPMOST, L"sysbar.panel", APP, WS_POPUP, wk.left, wk.top, 10, 10, g_main, nullptr, g_inst, nullptr);
  if (!wnd) return;
  sc = float(GetDpiForWindow(wnd)) / 96;
  ui = Ui{};
  lookSync();
  cv.fit(int(W * sc), 10);
  float need = render(nullptr);
  int w = int(W * sc), h = int(std::ceil(need * sc)), gap = int(12 * sc);
  cv.fit(w, h);
  int x = std::clamp(int(mid.x) - w / 2, int(wk.left) + gap, std::max(int(wk.left) + gap, int(wk.right) - w - gap));
  bool above = mid.y > (wk.top + wk.bottom) / 2;
  int y = above ? std::min(int(wk.bottom), int(at.top > wk.top && at.top < wk.bottom ? at.top : wk.bottom)) - h - gap : std::max(int(wk.top), int(at.bottom)) + gap;
  y = std::clamp(y, int(wk.top) + gap / 2, std::max(int(wk.top) + gap / 2, int(wk.bottom) - h));
  int round = 2;  // DWMWCP_ROUND
  BOOL dark = ui.t.dark;
  DwmSetWindowAttribute(wnd, 33, &round, sizeof round);
  DwmSetWindowAttribute(wnd, 20, &dark, sizeof dark);
  SetWindowPos(wnd, HWND_TOPMOST, x, y, w, h, SWP_SHOWWINDOW);
  SetForegroundWindow(wnd);
}

void panelShot(const str& dir) {
  ui = Ui{};
  sc = 2;
  cv.fit(int(W * sc), 10);
  float need = render(nullptr);
  cv.fit(int(W * sc), int(need * sc));
  render(nullptr);
  savePng(cv, dir + L"\\panel.png");
  cv.drop();
}
