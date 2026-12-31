// 設定和流量紀錄的視窗。
#include "app.h"
#include <dwmapi.h>

static HWND wnd = nullptr, box = nullptr;
static HFONT boxFont = nullptr;
static HBRUSH boxBrush = nullptr;
static Canvas cv;
static Ui ui;
static float sc = 1, ww = 800, wh = 640, scroll = 0, full = 0, grab = -1;
static int page = 0, editing = -1, ty = 0, tm = 0, yearly = 0;
static bool catching = false;
static std::vector<std::pair<str, str>> cards;
static const wchar_t* PAGES[] = {L"顯示", L"清理記憶體", L"提醒", L"流量紀錄", L"一般"};
static constexpr float NAV = 172;

static str hotText(int k) {
  if (!k) return L"沒有設定";
  str o;
  if (k & 0x200) o += L"Ctrl + ";
  if (k & 0x100) o += L"Alt + ";
  if (k & 0x400) o += L"Shift + ";
  if (k & 0x800) o += L"Win + ";
  wchar_t n[40] = {};
  UINT v = k & 255, sc = MapVirtualKeyW(v, MAPVK_VK_TO_VSC);
  if (v >= VK_PRIOR && v <= VK_DELETE) sc |= 0x100;
  GetKeyNameTextW(LONG(sc << 16), n, 39);
  return o + (n[0] ? str(n) : fmt(L"%u", v));
}

// 一頁裡面從上往下排
struct Flow {
  float x, y, w;
  Theme& t = ui.t;
  void head(const wchar_t* s, const wchar_t* sub = nullptr) {
    y += 12;
    text({x + 2, y, w, 24}, s, 14.5f, t.text, LEFT, 600);
    if (sub) text({x + 2 + textWidth(s, 14.5f, 600) + 12, y + 1, w - 120, 24}, sub, 12, t.dim);
    y += 32;
  }
  Rc row(float h) { Rc r{x, y, w, h}; fill(r, t.card, 6), frame(r, t.edge, 6), y += h + 4; return r; }
  Rc item(const wchar_t* a, const wchar_t* b, float right) {  // 左邊標題和說明，傳回右邊放元件的位置
    Rc r = row(b && *b ? 58 : 46);
    float tw = r.w - 28 - right - 12;
    if (b && *b) text({r.x + 14, r.y + 9, tw, 21}, a, 13.5f, t.text), text({r.x + 14, r.y + 30, tw, 18}, b, 12, t.dim);
    else text({r.x + 14, r.y, tw, r.h}, a, 13.5f, t.text);
    return {r.r() - 14 - right, r.y + (r.h - 30) / 2, right, 30};
  }
  void flip(const wchar_t* a, const wchar_t* b, int& v) { if (ui.toggle(item(a, b, 44), v)) changed(); }
  void pick(const wchar_t* a, const wchar_t* b, float wide, const std::vector<str>& names, int& v) { if (ui.seg(item(a, b, wide), names, v)) changed(); }
  void count(const wchar_t* a, const wchar_t* b, int& v, int lo, int hi, int by, const str& shown) { if (ui.step(item(a, b, 128), v, lo, hi, by, shown)) changed(); }
  void both(const wchar_t* a, const wchar_t* b, int& on, int& v, int lo, int hi, int by, const str& shown) {  // 開關＋數字
    Rc c = item(a, b, 188);
    bool e = ui.toggle({c.x + 144, c.y, 44, c.h}, on);
    if (on) e |= ui.step({c.x, c.y, 128, c.h}, v, lo, hi, by, shown);
    if (e) changed();
  }
  float para(const str& s) {
    float h = textHeight(s, 12.5f, w - 4);
    text({x + 2, y + 4, w - 4, h + 4}, s, 12.5f, t.dim, LEFT, 400, true);
    y += h + 12;
    return h;
  }
};

// ───────── 改顯示文字的輸入框 ─────────
static void editEnd(bool keep) {
  if (!box) return;
  HWND b = box;
  box = nullptr;
  if (keep && editing >= 0) {
    wchar_t s[32] = {};
    GetWindowTextW(b, s, 25);
    cf.text[editing] = s;
    changed();
  }
  editing = -1;
  DestroyWindow(b);
  prefPaint();
}
static LRESULT CALLBACK boxProc(HWND h, UINT m, WPARAM a, LPARAM b) {
  auto was = reinterpret_cast<WNDPROC>(GetWindowLongPtrW(h, GWLP_USERDATA));
  if (m == WM_KEYDOWN && (a == VK_RETURN || a == VK_ESCAPE)) { editEnd(a == VK_RETURN); return 0; }
  if (m == WM_CHAR && (a == '\r' || a == 27)) return 0;
  if (m == WM_KILLFOCUS) { later([] { editEnd(true); }); }
  return CallWindowProcW(was, h, m, a, b);
}
static void editStart(int item, Rc r) {
  editEnd(true);
  editing = item;
  int hpx = int(18 * sc);
  if (boxFont) DeleteObject(boxFont);
  boxFont = CreateFontW(-int(13 * sc), 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Microsoft JhengHei UI");
  box = CreateWindowExW(0, L"EDIT", cf.text[item].c_str(), WS_CHILD | WS_VISIBLE | ES_AUTOHSCROLL | ES_CENTER, int((r.x + 4) * sc), int((r.y + r.h / 2) * sc) - hpx / 2, int((r.w - 8) * sc), hpx, wnd, nullptr, g_inst, nullptr);
  SendMessageW(box, WM_SETFONT, WPARAM(boxFont), 0);
  SendMessageW(box, EM_LIMITTEXT, 24, 0);
  SetWindowLongPtrW(box, GWLP_USERDATA, SetWindowLongPtrW(box, GWLP_WNDPROC, LONG_PTR(boxProc)));
  SendMessageW(box, EM_SETSEL, 0, -1);
  SetFocus(box);
}

// ───────── 各頁 ─────────
static void pageShow(Flow& f) {
  Theme& t = ui.t;
  f.head(L"工作列");
  f.flip(L"顯示在工作列", L"點一下開面板，按右鍵有選單", cf.strip);
  int r = cf.rows - 1;
  if (ui.seg(f.item(L"排列", nullptr, 160), {L"一排", L"兩排"}, r)) cf.rows = r + 1, changed();
  f.pick(L"位置", nullptr, 160, {L"靠右", L"靠左"}, cf.left);
  f.count(L"往中間移一點", nullptr, cf.shift, -400, 1200, 4, std::to_wstring(cf.shift));
  f.count(L"字的大小", nullptr, cf.font, 7, 14, 1, std::to_wstring(cf.font));
  f.flip(L"粗體", nullptr, cf.bold);
  f.pick(L"文字顏色", L"自動：跟著工作列的深淺變", 260, {L"自動", L"白", L"黑", L"彩色"}, cf.color);
  f.pick(L"前面的名稱", nullptr, 160, {L"顯示", L"不顯示"}, cf.label);
  f.pick(L"網速單位", L"網路公司講的是 Mb/s，8 Mb/s 等於 1 MB/s", 160, {L"MB/s", L"Mb/s"}, cf.bits);

  f.head(L"要顯示的項目", L"按箭頭換順序，點右邊的名稱可以改字");
  Now n = senseNow();
  for (int i = 0; i < ITEMS; i++) {
    int k = cf.order[i];
    Rc c = f.row(44);
    if (ui.check({c.x + 14, c.y + 4, 190, 36}, ITEM[k].name, cf.on[k])) changed();
    text({c.x + 206, c.y, c.w - 206 - 206, c.h}, cellOf(k, n).value, 13, t.dim);
    Rc lb{c.r() - 14 - 184, c.y + 8, 108, 28};
    bool o, p;
    fill(lb, t.field, 5), frame(lb, editing == k ? t.acc : t.edge, 5);
    if (ui.press(lb, o, p)) later([k, lb] { editStart(k, lb); });
    if (editing != k) {
      if (o) fill(lb, t.hover, 5);
      text(lb.in(4), cf.text[k].empty() ? L"（沒有）" : cf.text[k], 13, cf.text[k].empty() ? t.dim : t.text, MID);
    }
    Rc up{c.r() - 14 - 66, c.y + 8, 30, 28}, dn{c.r() - 14 - 30, c.y + 8, 30, 28};
    auto arrow = [&](Rc a, bool down, bool can) {
      bool go = ui.press(a, o, p) && can;
      if (o && can) fill(a, p ? t.press : t.hover, 5);
      float x = a.x + a.w / 2, y = a.y + a.h / 2, d = down ? 3.f : -3.f;
      poly({{x - 5, y - d}, {x, y + d}, {x + 5, y - d}}, can ? t.text : fade(t.dim, .4f), false, 1.6f);
      return go;
    };
    if (arrow(up, false, i > 0)) std::swap(cf.order[i], cf.order[i - 1]), changed();
    if (arrow(dn, true, i < ITEMS - 1)) std::swap(cf.order[i], cf.order[i + 1]), changed();
  }
  f.head(L"其他地方");
  f.flip(L"浮動小視窗", L"可以拖到任何地方，全螢幕時會自動躲起來", cf.floating);
  if (cf.floating) f.flip(L"滑鼠直接穿過去", L"開了就點不到它，也拖不動", cf.fpass);
  f.pick(L"右下角的圖示", nullptr, 280, {L"記憶體數字", L"圖示", L"不要"}, cf.tray);
}

static void pageClean(Flow& f) {
  Theme& t = ui.t;
  Now n = senseNow();
  f.y += 8;
  Rc c = f.row(76);
  text({c.x + 16, c.y + 12, 90, 34}, fmt(L"%.0f%%", n.mem), 26, t.text, LEFT, 600);
  text({c.x + 104, c.y + 16, 240, 28}, sizeText(n.used) + L" / " + sizeText(n.total), 13.5f, t.text);
  str done = cleanedText();
  text({c.x + 16, c.y + 46, c.w - 160, 20}, done.empty() ? (elevated() ? L"" : L"現在是一般權限，只清得到自己開的程式") : done, 12.5f, done.empty() ? t.warn : t.acc, LEFT, done.empty() ? 400 : 600);
  if (ui.button({c.r() - 14 - 110, c.y + 21, 110, 34}, cleaning() ? L"清理中…" : L"立刻清理", 1, !cleaning())) act(A_CLEAN);
  f.para(L"Windows 會自己管理記憶體，平常不用清，快用完的時候清最有用。\n清完數字會降下來，但程式要用的東西得重新載入，剛清完可能會頓一下。");
  f.head(L"要清哪些");
  struct { int bit; const wchar_t *a, *b; } all[] = {
      {C_WORK, L"各個程式佔著的記憶體", L"清最多的一項"}, {C_FILE, L"系統的檔案快取", nullptr}, {C_LOW, L"不太會再用到的待命記憶體", nullptr},
      {C_REG, L"登錄檔快取", nullptr}, {C_MERGE, L"合併內容一樣的記憶體", nullptr},
      {C_STANDBY, L"全部的待命記憶體", L"清完後，開過的程式和檔案要重新從硬碟讀，會慢一陣子"},
      {C_MODIFIED, L"還沒寫進硬碟的記憶體", L"會先寫進硬碟，可能要等幾秒"}, {C_VOLUME, L"還沒存完的檔案", L"讓硬碟馬上存好，可能要等幾秒"}};
  for (auto& a : all) {
    Rc r = f.row(a.b ? 58 : 44);
    int was = cf.clean;
    if (ui.check({r.x + 14, r.y + (a.b ? 6 : 4), r.w - 28, a.b ? 28.f : 36.f}, a.a, cf.clean, a.bit)) { if (!cf.clean) cf.clean = was; changed(); }
    if (a.b) text({r.x + 42, r.y + 32, r.w - 56, 18}, a.b, 12, t.dim);
  }
  f.head(L"自動清理");
  f.both(L"用太多時自動清", L"兩次之間至少隔 10 分鐘", cf.autoOn, cf.autoAt, 50, 98, 1, fmt(L"超過 %d%%", cf.autoAt));
  f.both(L"定時清", nullptr, cf.timeOn, cf.timeMin, 5, 1440, 5, fmt(L"每 %d 分鐘", cf.timeMin));
  f.flip(L"全螢幕時先不清", L"玩遊戲、看影片、簡報時不會突然頓一下", cf.polite);
  f.head(L"操作");
  Rc h = f.item(L"快速鍵", L"在任何程式裡按都有用。按 Delete 可以取消", 170);
  if (ui.button(h, catching ? L"請按下組合鍵…" : hotText(cf.hotkey), catching ? 1 : 0)) catching = !catching;
  f.flip(L"按滑鼠中鍵清理", L"在工作列那一塊或右下角的圖示上按", cf.middle);
  f.flip(L"清完跳通知", nullptr, cf.tell);
}

static void pageWarn(Flow& f) {
  f.y += 8;
  f.para(L"超過設定的數字時，右下角會跳通知。同一件事 10 分鐘內只提醒一次。");
  f.both(L"記憶體用太多", nullptr, cf.aMem, cf.aMemAt, 50, 99, 1, fmt(L"超過 %d%%", cf.aMemAt));
  f.both(L"CPU 太熱", elevated() ? nullptr : L"用系統管理員權限執行才讀得到，在「一般」裡打開", cf.aCpu, cf.aCpuAt, 50, 110, 1, fmt(L"超過 %d°C", cf.aCpuAt));
  f.both(L"顯示卡太熱", nullptr, cf.aGpu, cf.aGpuAt, 50, 110, 1, fmt(L"超過 %d°C", cf.aGpuAt));
  f.both(L"今天流量太多", nullptr, cf.aDay, cf.aDayAt, 1, 9999, cf.aDayAt >= 100 ? 10 : cf.aDayAt >= 20 ? 5 : 1, fmt(L"超過 %d GB", cf.aDayAt));
}

static int daysIn(int y, int m) { return m == 2 ? (y % 4 == 0 && y % 100 != 0 || y % 400 == 0 ? 29 : 28) : m == 4 || m == 6 || m == 9 || m == 11 ? 30 : 31; }
static void pageTraffic(Flow& f) {
  Theme& t = ui.t;
  int now = today();
  if (!ty) ty = now / 10000, tm = now / 100 % 100;
  auto all = daysAll();
  std::vector<Day> v(yearly ? 12 : size_t(daysIn(ty, tm)));
  Day sum;
  for (auto& [k, d] : all) {
    if (k / 10000 != ty || !yearly && k / 100 % 100 != tm) continue;
    auto& s = v[size_t(yearly ? k / 100 % 100 - 1 : k % 100 - 1)];
    s.up += d.up, s.down += d.down, sum.up += d.up, sum.down += d.down;
  }
  f.y += 8;
  int first = all.empty() ? now : all.begin()->first, cur = yearly ? ty : ty * 100 + tm, lo = yearly ? first / 10000 : first / 100, hi = yearly ? now / 10000 : now / 100;
  bool o, p;
  auto turn = [&](Rc a, bool right, bool can) {
    bool go = ui.press(a, o, p) && can;
    fill(a, t.field, 5), frame(a, t.edge, 5);
    if (o && can) fill(a, p ? t.press : t.hover, 5);
    float x = a.x + a.w / 2, y = a.y + a.h / 2, d = right ? 3.f : -3.f;
    poly({{x - d, y - 5}, {x + d, y}, {x - d, y + 5}}, can ? t.text : fade(t.dim, .4f), false, 1.6f);
    return go;
  };
  if (turn({f.x, f.y, 32, 32}, false, cur > lo)) { if (yearly) ty--; else if (--tm < 1) tm = 12, ty--; }
  text({f.x + 36, f.y, 128, 32}, yearly ? fmt(L"%d 年", ty) : fmt(L"%d 年 %d 月", ty, tm), 15, t.text, MID, 600);
  if (turn({f.x + 168, f.y, 32, 32}, true, cur < hi)) { if (yearly) ty++; else if (++tm > 12) tm = 1, ty++; }
  if (ui.seg({f.x + f.w - 160, f.y, 160, 32}, {L"看一個月", L"看一年"}, yearly) && !yearly && ty * 100 + tm > now / 100) tm = now / 100 % 100;
  f.y += 44;

  Rc c = f.row(330);
  text({c.x + 16, c.y + 12, c.w / 2, 30}, sizeText(sum.all()), 24, t.text, LEFT, 600);
  Rc key{c.r() - 16 - 220, c.y + 18, 220, 20};
  str a = L"下載 " + sizeText(sum.down), b = L"上傳 " + sizeText(sum.up);
  float bw = textWidth(b, 12.5f), aw = textWidth(a, 12.5f);
  text(key, b, 12.5f, t.text, RIGHT), fill({key.r() - bw - 16, key.y + 5, 10, 10}, t.up, 2);
  text({key.x, key.y, key.w - bw - 32, key.h}, a, 12.5f, t.text, RIGHT), fill({key.r() - bw - 32 - aw - 16, key.y + 5, 10, 10}, t.acc, 2);

  u64 top = 1 << 20;
  for (auto& d : v) top = std::max(top, d.all());
  double unit = 1, x = double(top);  // 刻度取整齊的數字
  while (x >= 1024) x /= 1024, unit *= 1024;
  double stp = 1;
  for (double k : {1., 2., 5., 10., 20., 50., 100., 200., 500.}) { stp = k; if (x / k <= 4) break; }
  double peak = std::ceil(x / stp) * stp * unit;
  Rc g{c.x + 66, c.y + 62, c.w - 66 - 16, 208};
  for (double m = 0; m <= peak * 1.001; m += stp * unit) {
    float y = g.b() - float(m / peak) * g.h;
    stroke(g.x, y, g.r(), y, t.edge);
    text({c.x + 6, y - 9, 52, 18}, m ? sizeText(u64(m)) : L"0", 11, t.dim, RIGHT);
  }
  float slot = g.w / float(v.size()), bar = std::min(slot * .68f, 34.f);
  int over = -1;
  for (size_t i = 0; i < v.size(); i++) {
    float x0 = g.x + slot * float(i) + (slot - bar) / 2, d = float(double(v[i].down) / peak) * g.h, u = float(double(v[i].up) / peak) * g.h;
    Rc hit{g.x + slot * float(i), g.y, slot, g.h + 20};
    ui.spot(hit);
    if (ui.view.has(ui.mx, ui.my) && hit.has(ui.mx, ui.my)) over = int(i), fill({hit.x, g.y, slot, g.h}, t.hover, 3);
    if (v[i].down) fill({x0, g.b() - std::max(d, 1.f), bar, std::max(d, 1.f)}, t.acc, std::min(2.f, d / 2));
    if (v[i].up) fill({x0, g.b() - d - 1 - std::max(u, 1.f), bar, std::max(u, 1.f)}, t.up, std::min(2.f, u / 2));
    bool mark = yearly || i % 5 == 4 || !i;
    if (mark) text({x0 - 20, g.b() + 3, bar + 40, 18}, yearly ? fmt(L"%d月", int(i) + 1) : fmt(L"%d", int(i) + 1), 11, t.dim, MID);
  }
  str tip = L"把滑鼠移到長條上看詳細";
  if (over >= 0) {
    auto& d = v[size_t(over)];
    tip = (yearly ? fmt(L"%d 月", over + 1) : fmt(L"%d 月 %d 日", tm, over + 1)) + L"　共 " + sizeText(d.all()) + L"　下載 " + sizeText(d.down) + L"　上傳 " + sizeText(d.up);
  }
  text({c.x + 16, c.b() - 36, c.w - 32, 26}, tip, 13, over >= 0 ? t.text : t.dim, MID);
  Day td = dayToday(), every;
  int cnt = 0;
  for (auto& [k, d] : all) every.up += d.up, every.down += d.down, cnt++;
  f.item(L"今天", nullptr, 0), text({f.x, f.y - 50, f.w - 16, 46}, sizeText(td.all()), 14, t.text, RIGHT, 600);
  f.item(fmt(L"全部紀錄（%d 天）", cnt).c_str(), nullptr, 0), text({f.x, f.y - 50, f.w - 16, 46}, sizeText(every.all()), 14, t.text, RIGHT, 600);
}

static void pageMore(Flow& f) {
  Theme& t = ui.t;
  f.y += 8;
  int logon = bootLogon(), admin = bootAdmin();
  if (ui.toggle(f.item(L"開機自動啟動", nullptr, 44), logon)) boot(logon, admin);
  if (ui.toggle(f.item(L"用系統管理員權限執行", L"看 CPU 溫度、完整清理記憶體都需要。打開時會問一次，之後不會再問", 44), admin)) boot(logon, admin);
  str why = booting() ? str(L"等你在權限視窗按「是」…") : bootText();
  if (!why.empty()) text({f.x + 2, f.y + 2, f.w, 22}, why, 12.5f, t.warn), f.y += 28;
  f.count(L"多久更新一次", nullptr, cf.every, 1, 10, 1, fmt(L"%d 秒", cf.every));
  f.flip(L"連點兩下開工作管理員", nullptr, cf.click2);
  f.head(L"要算哪一張網路卡");
  auto radio = [&](const str& id, const str& name, const wchar_t* sub) {
    Rc r = f.row(sub ? 58 : 44);
    bool o, p, on = cf.adapter == id;
    if (ui.press(r, o, p, 6) && !on) cf.adapter = id, changed();
    if (o) fill(r, t.hover, 6);
    Rc k{r.x + 14, r.y + (r.h - 18) / 2, 18, 18};
    if (on) fill(k, t.acc, 9), fill(k.in(5), t.onacc, 4); else frame(k, t.dim, 9);
    text({r.x + 42, r.y + (sub ? 9.f : 0.f), r.w - 56, sub ? 21.f : r.h}, name, 13.5f, t.text);
    if (sub) text({r.x + 42, r.y + 30, r.w - 56, 18}, sub, 12, t.dim);
  };
  radio(L"", L"自動", L"把有連線的網路卡加起來，換 Wi‑Fi 或插網路線都不用改");
  for (auto& a : cards) radio(a.first, a.second, nullptr);
  f.head(L"關於");
  f.item(fmt(L"%ls %ls", APP, VER).c_str(), (L"設定和流量紀錄放在 " + dataDir()).c_str(), 0);
  f.para(L"不想用了：先關掉上面的兩個開關，再把整個資料夾刪掉，電腦裡不會留下東西。");
}

// ───────── 視窗 ─────────
static void render() {
  ui.t = themeApp();
  Theme& t = ui.t;
  drawBegin(cv, sc, t.bg);
  ui.start();
  ui.view = {0, 0, NAV, wh};
  for (int i = 0; i < 5; i++) {
    Rc r{8, 12 + float(i) * 40, NAV - 16, 36};
    bool o, p;
    if (ui.press(r, o, p)) later([i] { prefOpen(i); });
    if (page == i || o) fill(r, page == i ? t.press.a > 0 ? fade(t.hover, 1.4f) : t.hover : t.hover, 5);
    if (page == i) fill({r.x, r.y + 10, 3, 16}, t.acc, 1.5f);
    text({r.x + 14, r.y, r.w - 18, r.h}, PAGES[i], 14, t.text, LEFT, page == i ? 600 : 400);
  }
  Rc view{NAV, 0, ww - NAV, wh};
  ui.view = view;
  clip(view);
  Flow f{NAV + 12, 12 - scroll, std::min(view.w - 36, 700.f)};
  text({f.x + 2, f.y, f.w, 36}, PAGES[page], 21, t.text, LEFT, 600);
  f.y += 40;
  switch (page) { case 0: pageShow(f); break; case 1: pageClean(f); break; case 2: pageWarn(f); break; case 3: pageTraffic(f); break; default: pageMore(f); }
  full = f.y + scroll + 16;
  unclip();
  if (full > wh) {
    ui.spot({ww - 14, 0, 14, wh});
    float h = std::max(36.f, wh * wh / full), y = (wh - h) * scroll / (full - wh);
    bool hot = grab >= 0 || ui.mx > ww - 14;
    fill({ww - (hot ? 10.f : 6.f), y + 2, hot ? 7.f : 3.f, h - 4}, fade(t.dim, hot ? .9f : .5f), 3);
  }
  ui.finish();
  drawEnd();
}
static void bound() { scroll = std::clamp(scroll, 0.f, std::max(0.f, full - wh)); }

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM a, LPARAM b) {
  auto redraw = [&] { InvalidateRect(h, nullptr, FALSE); };
  switch (m) {
    case WM_SIZE:
      if (a == SIZE_MINIMIZED) return 0;
      ww = float(LOWORD(b)) / sc, wh = float(HIWORD(b)) / sc;
      cv.fit(LOWORD(b), HIWORD(b));
      editEnd(true), bound(), redraw();
      return 0;
    case WM_GETMINMAXINFO: reinterpret_cast<MINMAXINFO*>(b)->ptMinTrackSize = {LONG(700 * sc), LONG(420 * sc)}; return 0;
    case WM_DPICHANGED: {
      sc = float(HIWORD(a)) / 96;
      auto* r = reinterpret_cast<RECT*>(b);
      SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE);
      return 0;
    }
    case WM_PAINT: {
      PAINTSTRUCT p;
      HDC dc = BeginPaint(h, &p);
      render();
      float was = scroll;
      bound();
      if (was != scroll) render();
      BitBlt(dc, 0, 0, cv.w, cv.h, cv.dc, 0, 0, SRCCOPY);
      EndPaint(h, &p);
      if (ui.any) redraw();
      return 0;
    }
    case WM_ERASEBKGND: return 1;
    case WM_CTLCOLOREDIT: {
      Color c = ui.t.field;
      COLORREF k = RGB(int(c.r * 255), int(c.g * 255), int(c.b * 255));
      if (boxBrush) DeleteObject(boxBrush);
      boxBrush = CreateSolidBrush(k);
      SetBkColor(HDC(a), k), SetTextColor(HDC(a), ui.t.dark ? RGB(255, 255, 255) : RGB(26, 26, 26));
      return LRESULT(boxBrush);
    }
    case WM_MOUSEMOVE: {
      ui.mx = float(GET_X_LPARAM(b)) / sc, ui.my = float(GET_Y_LPARAM(b)) / sc;
      if (grab >= 0) {
        float k = std::max(36.f, wh * wh / full);
        scroll = (ui.my - grab) / std::max(1.f, wh - k) * (full - wh), bound();
      }
      TRACKMOUSEEVENT t{sizeof t, TME_LEAVE, h, 0};
      TrackMouseEvent(&t);
      if (grab >= 0 || ui.moved()) redraw();
      return 0;
    }
    case WM_MOUSELEAVE:
      if (ui.down) return 0;
      ui.mx = ui.my = -1e6f;
      if (ui.moved()) redraw();
      return 0;
    case WM_LBUTTONDOWN:
      ui.mx = float(GET_X_LPARAM(b)) / sc, ui.my = float(GET_Y_LPARAM(b)) / sc;
      if (box) SetFocus(h);
      SetCapture(h);
      if (ui.mx > ww - 14 && full > wh) {
        float k = std::max(36.f, wh * wh / full), y = (wh - k) * scroll / (full - wh);
        if (ui.my < y || ui.my > y + k) scroll = (ui.my - k / 2) / std::max(1.f, wh - k) * (full - wh), bound(), y = (wh - k) * scroll / (full - wh);
        grab = ui.my - y;
        redraw();
        return 0;
      }
      ui.down = ui.hit = true;
      SetTimer(h, 1, 380, nullptr);
      redraw(), UpdateWindow(h);  // 馬上重畫，按得再快也不會漏掉
      return 0;
    case WM_TIMER:
      if (ui.down) SetTimer(h, 1, 45, nullptr), ui.tick = true, redraw(); else KillTimer(h, 1);
      return 0;
    case WM_LBUTTONUP:
      ReleaseCapture(), KillTimer(h, 1);
      if (grab >= 0) { grab = -1; redraw(); return 0; }
      ui.mx = float(GET_X_LPARAM(b)) / sc, ui.my = float(GET_Y_LPARAM(b)) / sc;
      ui.down = false, ui.up = true;
      redraw(), UpdateWindow(h);
      return 0;
    case WM_MOUSEWHEEL:
      editEnd(true);
      scroll -= float(GET_WHEEL_DELTA_WPARAM(a)) / 120 * 72, bound(), redraw();
      return 0;
    case WM_SYSKEYDOWN:
    case WM_KEYDOWN:
      if (catching) {
        if (a == VK_CONTROL || a == VK_MENU || a == VK_SHIFT || a == VK_LWIN || a == VK_RWIN) return 0;
        auto on = [](int k) { return GetKeyState(k) < 0; };
        int k = int(a) | (on(VK_CONTROL) ? 0x200 : 0) | (on(VK_MENU) ? 0x100 : 0) | (on(VK_SHIFT) ? 0x400 : 0) | (on(VK_LWIN) || on(VK_RWIN) ? 0x800 : 0);
        if (a == VK_DELETE && !(k >> 8)) cf.hotkey = 0, catching = false, changed();
        else if (a == VK_ESCAPE) catching = false;
        else if (k >> 8 || a >= VK_F1 && a <= VK_F24) cf.hotkey = k, catching = false, changed();  // 只按一個字母會害別的程式打不了字
        redraw();
        return 0;
      }
      if (m == WM_SYSKEYDOWN) break;
      if (a == VK_ESCAPE) { DestroyWindow(h); return 0; }
      if (a == VK_NEXT || a == VK_PRIOR || a == VK_UP || a == VK_DOWN || a == VK_HOME || a == VK_END) {
        scroll += a == VK_NEXT ? wh * .85f : a == VK_PRIOR ? -wh * .85f : a == VK_UP ? -48 : a == VK_DOWN ? 48 : a == VK_HOME ? -1e6f : 1e6f;
        bound();
      } else ui.key = int(a);
      redraw();
      return 0;
    case WM_ACTIVATE: if (LOWORD(a) == WA_INACTIVE) catching = false, redraw(); return 0;
    case WM_NCDESTROY: wnd = box = nullptr, editing = -1, catching = false; cv.drop(), lookSync(); break;
  }
  return DefWindowProcW(h, m, a, b);
}

bool prefItems() { return wnd && page == 0 && IsWindowVisible(wnd) && !IsIconic(wnd); }
void prefPaint() { if (wnd && IsWindowVisible(wnd) && !IsIconic(wnd)) InvalidateRect(wnd, nullptr, FALSE); }
void prefOpen(int p) {
  if (wnd && p != page) editEnd(true), scroll = 0;
  page = p, catching = false;
  if (!wnd) {
    static ATOM cls = [] {
      WNDCLASSEXW c{sizeof c, CS_HREDRAW | CS_VREDRAW, proc, 0, 0, g_inst, appIcon(32), LoadCursorW(nullptr, IDC_ARROW), nullptr, nullptr, L"sysbar.pref", appIcon(16)};
      return RegisterClassExW(&c);
    }();
    (void)cls;
    scroll = 0, ty = 0, ui = Ui{}, ui.t = themeApp(), cards = adapters();
    POINT c;
    GetCursorPos(&c);
    HMONITOR mon = MonitorFromPoint(c, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{sizeof mi};
    GetMonitorInfoW(mon, &mi);
    wnd = CreateWindowExW(0, L"sysbar.pref", APP, WS_OVERLAPPEDWINDOW, mi.rcWork.left + 40, mi.rcWork.top + 40, 100, 100, nullptr, nullptr, g_inst, nullptr);
    if (!wnd) return;
    sc = float(GetDpiForWindow(wnd)) / 96;
    BOOL dark = ui.t.dark;
    DwmSetWindowAttribute(wnd, 20, &dark, sizeof dark);
    int w = std::min(int(860 * sc), int(mi.rcWork.right - mi.rcWork.left)), h = std::min(int(680 * sc), int(mi.rcWork.bottom - mi.rcWork.top));
    SetWindowPos(wnd, nullptr, (mi.rcWork.left + mi.rcWork.right - w) / 2, (mi.rcWork.top + mi.rcWork.bottom - h) / 2, w, h, SWP_NOZORDER | SWP_SHOWWINDOW);
  } else if (IsIconic(wnd)) ShowWindow(wnd, SW_RESTORE);
  lookSync();
  InvalidateRect(wnd, nullptr, FALSE);
  SetForegroundWindow(wnd);
}
void prefShot(const str& dir) {
  sc = 1.5f, ww = 860, cards = adapters();
  for (int i = 0; i < 5; i++) {
    page = i, scroll = 0, ui = Ui{}, wh = 640;
    cv.fit(int(ww * sc), int(wh * sc));
    render();
    wh = std::max(full, 300.f);  // 整頁一次拍完
    cv.fit(int(ww * sc), int(wh * sc));
    if (i == 3) ui.mx = 500, ui.my = 300;
    render();
    savePng(cv, dir + fmt(L"\\pref%d.png", i));
  }
  cv.drop();
}
