#include "ui.h"
#include <wincodec.h>

// ───────── 顏色 ─────────
static DWORD regInt(const wchar_t* path, const wchar_t* name, DWORD other) {
  DWORD v = other, n = sizeof v;
  RegGetValueW(HKEY_CURRENT_USER, path, name, RRF_RT_REG_DWORD, nullptr, &v, &n);
  return v;
}
static const wchar_t* LOOK = L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize";
bool darkBar() { return !regInt(LOOK, L"SystemUsesLightTheme", 0); }

Theme themeApp() {
  bool d = !regInt(LOOK, L"AppsUseLightTheme", 1);
  BYTE pal[32] = {};
  DWORD n = sizeof pal;
  bool have = !RegGetValueW(HKEY_CURRENT_USER, L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\Accent", L"AccentPalette", RRF_RT_REG_BINARY, nullptr, pal, &n) && n == 32;
  BYTE* p = pal + (d ? 4 : 16);  // 深色用淺一點的主題色，淺色用深一點的，字才看得清楚
  Color acc = have ? rgb(unsigned(p[0]) << 16 | p[1] << 8 | p[2]) : rgb(d ? 0x60CDFF : 0x005FB8);
  if (d) return {true, rgb(0x202020), rgb(0x2B2B2B), rgb(0xFFFFFF, .08f), rgb(0xFFFFFF), rgb(0xB4B4B4), acc, rgb(0x000000), rgb(0xFFFFFF, .07f), rgb(0xFFFFFF, .04f), rgb(0x383838), rgb(0xFFB454), rgb(0xFF7B72), rgb(0xF7A35C)};
  return {false, rgb(0xF3F3F3), rgb(0xFFFFFF), rgb(0x000000, .09f), rgb(0x1A1A1A), rgb(0x5C5C5C), acc, rgb(0xFFFFFF), rgb(0x000000, .05f), rgb(0x000000, .03f), rgb(0xFBFBFB), rgb(0x9A5B00), rgb(0xC42B1C), rgb(0xB8590B)};
}

// ───────── 畫布 ─────────
void Canvas::fit(int W, int H) {
  W = std::max(W, 1), H = std::max(H, 1);
  if (W == w && H == h && dc) return;
  drop();
  BITMAPINFO b{};
  b.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -H, 1, 32, BI_RGB, 0, 0, 0, 0, 0};
  dc = CreateCompatibleDC(nullptr);
  bm = CreateDIBSection(dc, &b, DIB_RGB_COLORS, &px, nullptr, 0);
  old = SelectObject(dc, bm);
  static int last = 0;
  w = W, h = H, id = ++last;
}
void Canvas::drop() {
  if (dc) SelectObject(dc, old), DeleteObject(bm), DeleteDC(dc);
  dc = nullptr, bm = nullptr, px = nullptr, w = h = 0;
}

static ID2D1Factory* d2 = nullptr;
static IDWriteFactory* dw = nullptr;
static ID2D1DCRenderTarget* rt = nullptr;
static ID2D1SolidColorBrush* br = nullptr;
static const wchar_t* face = L"Segoe UI";
static int bound = 0;  // 現在接著哪一塊畫布

static bool target() {
  if (rt) return true;
  auto p = D2D1::RenderTargetProperties(D2D1_RENDER_TARGET_TYPE_SOFTWARE, D2D1::PixelFormat(DXGI_FORMAT_B8G8R8A8_UNORM, D2D1_ALPHA_MODE_PREMULTIPLIED), 96, 96);  // 用處理器畫，省掉整套顯示卡程式庫的記憶體
  if (FAILED(d2->CreateDCRenderTarget(&p, &rt))) return false;
  rt->CreateSolidColorBrush(D2D1::ColorF(0, 0, 0), &br);
  rt->SetTextAntialiasMode(D2D1_TEXT_ANTIALIAS_MODE_GRAYSCALE);
  return true;
}
bool drawInit() {
  if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED, __uuidof(ID2D1Factory), nullptr, reinterpret_cast<void**>(&d2)))) return false;
  if (FAILED(DWriteCreateFactory(DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory), reinterpret_cast<IUnknown**>(&dw)))) return false;
  IDWriteFontCollection* fc = nullptr;
  if (SUCCEEDED(dw->GetSystemFontCollection(&fc))) {
    UINT32 i;
    BOOL have = FALSE;
    if (SUCCEEDED(fc->FindFamilyName(L"Segoe UI Variable Text", &i, &have)) && have) face = L"Segoe UI Variable Text";
    fc->Release();
  }
  return target();
}
void drawBegin(Canvas& c, float scale, Color back) {
  if (!target()) return;
  if (bound != c.id) {  // 重新接一次要整塊重配記憶體，同一塊畫布就不用
    RECT r{0, 0, c.w, c.h};
    rt->BindDC(c.dc, &r);
    bound = c.id;
  }
  rt->SetDpi(96 * scale, 96 * scale);
  rt->BeginDraw();
  rt->SetTransform(D2D1::Matrix3x2F::Identity());
  rt->Clear(back);
}
void drawEnd() {
  if (!rt) return;
  if (rt->EndDraw() == HRESULT(D2DERR_RECREATE_TARGET)) br->Release(), rt->Release(), br = nullptr, rt = nullptr, bound = 0;
  GdiFlush();
}
static D2D1_RECT_F box(Rc r) { return {r.x, r.y, r.r(), r.b()}; }
void fill(Rc r, Color c, float round) {
  br->SetColor(c);
  if (round > 0) { D2D1_ROUNDED_RECT q{box(r), round, round}; rt->FillRoundedRectangle(q, br); }
  else { auto q = box(r); rt->FillRectangle(q, br); }
}
void frame(Rc r, Color c, float round, float w) {
  br->SetColor(c);
  D2D1_ROUNDED_RECT q{box(r.in(w / 2)), round, round};
  rt->DrawRoundedRectangle(q, br, w);
}
void stroke(float x1, float y1, float x2, float y2, Color c, float w) {
  br->SetColor(c);
  rt->DrawLine({x1, y1}, {x2, y2}, br, w);
}
void poly(const std::vector<D2D1_POINT_2F>& p, Color c, bool solid, float w) {
  if (p.size() < 2) return;
  ID2D1PathGeometry* g = nullptr;
  ID2D1GeometrySink* s = nullptr;
  if (FAILED(d2->CreatePathGeometry(&g))) return;
  if (SUCCEEDED(g->Open(&s))) {
    s->BeginFigure(p[0], solid ? D2D1_FIGURE_BEGIN_FILLED : D2D1_FIGURE_BEGIN_HOLLOW);
    s->AddLines(p.data() + 1, UINT32(p.size() - 1));
    s->EndFigure(solid ? D2D1_FIGURE_END_CLOSED : D2D1_FIGURE_END_OPEN);
    s->Close();
    s->Release();
    br->SetColor(c);
    if (solid) rt->FillGeometry(g, br); else rt->DrawGeometry(g, br, w);
  }
  g->Release();
}
void clip(Rc r) { auto q = box(r); rt->PushAxisAlignedClip(q, D2D1_ANTIALIAS_MODE_ALIASED); }
void unclip() { rt->PopAxisAlignedClip(); }

static IDWriteTextFormat* format(float size, int weight) {
  static std::map<int, IDWriteTextFormat*> all;
  auto& f = all[int(size * 10) * 1000 + weight];
  if (!f) dw->CreateTextFormat(face, nullptr, DWRITE_FONT_WEIGHT(weight), DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, size, L"zh-TW", &f);
  return f;
}
static IDWriteTextLayout* layout(const str& s, float size, int weight, float w, float h) {
  IDWriteTextLayout* l = nullptr;
  auto f = format(size, weight);
  if (f) dw->CreateTextLayout(s.c_str(), UINT32(s.size()), f, std::max(w, 0.f), std::max(h, 0.f), &l);
  return l;
}
float textWidth(const str& s, float size, int weight) {
  auto l = layout(s, size, weight, 1e5f, 1e3f);
  if (!l) return 0;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  l->Release();
  return m.widthIncludingTrailingWhitespace;
}
float textHeight(const str& s, float size, float width, int weight) {
  auto l = layout(s, size, weight, width, 1e4f);
  if (!l) return 0;
  DWRITE_TEXT_METRICS m{};
  l->GetMetrics(&m);
  l->Release();
  return m.height;
}
void text(Rc r, const str& s, float size, Color c, int align, int weight, bool wrap) {
  auto l = layout(s, size, weight, r.w, r.h);
  if (!l) return;
  l->SetTextAlignment(align == MID ? DWRITE_TEXT_ALIGNMENT_CENTER : align == RIGHT ? DWRITE_TEXT_ALIGNMENT_TRAILING : DWRITE_TEXT_ALIGNMENT_LEADING);
  if (!wrap) {
    l->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP), l->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
    IDWriteInlineObject* dots = nullptr;
    DWRITE_TRIMMING t{DWRITE_TRIMMING_GRANULARITY_CHARACTER, 0, 0};
    if (SUCCEEDED(dw->CreateEllipsisTrimmingSign(format(size, weight), &dots))) l->SetTrimming(&t, dots), dots->Release();
  }
  br->SetColor(c);
  rt->DrawTextLayout({r.x, r.y}, l, br, D2D1_DRAW_TEXT_OPTIONS_NONE);
  l->Release();
}

bool savePng(Canvas& c, const str& path) {
  IWICImagingFactory* f = nullptr;
  IWICStream* s = nullptr;
  IWICBitmapEncoder* e = nullptr;
  IWICBitmapFrameEncode* fr = nullptr;
  bool ok = false;
  WICPixelFormatGUID pf = GUID_WICPixelFormat32bppPBGRA;
  if (SUCCEEDED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, __uuidof(IWICImagingFactory), reinterpret_cast<void**>(&f))) &&
      SUCCEEDED(f->CreateStream(&s)) && SUCCEEDED(s->InitializeFromFilename(path.c_str(), GENERIC_WRITE)) &&
      SUCCEEDED(f->CreateEncoder(GUID_ContainerFormatPng, nullptr, &e)) && SUCCEEDED(e->Initialize(s, WICBitmapEncoderNoCache)) &&
      SUCCEEDED(e->CreateNewFrame(&fr, nullptr)) && SUCCEEDED(fr->Initialize(nullptr)) && SUCCEEDED(fr->SetSize(c.w, c.h))) {
    IWICBitmap* b = nullptr;
    if (SUCCEEDED(f->CreateBitmapFromMemory(c.w, c.h, pf, c.w * 4, c.w * c.h * 4, static_cast<BYTE*>(c.px), &b))) {
      WICPixelFormatGUID want = GUID_WICPixelFormat32bppBGRA;
      fr->SetPixelFormat(&want);
      ok = SUCCEEDED(fr->WriteSource(b, nullptr)) && SUCCEEDED(fr->Commit()) && SUCCEEDED(e->Commit());
      b->Release();
    }
  }
  for (IUnknown* u : {(IUnknown*)fr, (IUnknown*)e, (IUnknown*)s, (IUnknown*)f}) if (u) u->Release();
  return ok;
}

// ───────── 元件 ─────────
void Ui::spot(Rc r) {
  float x = std::max(r.x, view.x), y = std::max(r.y, view.y);
  spots.push_back({x, y, std::min(r.r(), view.r()) - x, std::min(r.b(), view.b()) - y});
}
int Ui::find() const {
  for (size_t i = 0; i < spots.size(); i++) if (spots[i].has(mx, my)) return int(i);
  return -1;
}
void Ui::start() { ids = 0, any = false, spots.clear(); }
void Ui::finish() {
  if (key == VK_TAB && ids) ring = true, focus = GetKeyState(VK_SHIFT) < 0 ? (focus <= 1 ? ids : focus - 1) : focus % ids + 1, any = true;
  if (up) hold = 0;
  hit = up = tick = false, key = 0, at = find();
}
bool Ui::press(Rc r, bool& over, bool& pushed, float round) {
  int id = ++ids;
  spot(r);
  over = view.has(mx, my) && r.has(mx, my) && (!hold || hold == id);
  if (hit && over) hold = id, focus = id, ring = false, reps = 0;
  pushed = down && hold == id && over;
  bool go = up && hold == id && over;
  if (focus == id && ring) {
    frame({r.x - 2, r.y - 2, r.w + 4, r.h + 4}, t.text, round + 2, 2);
    if (key == VK_RETURN || key == VK_SPACE) go = true;
  }
  if (go) any = true;
  return go;
}
bool Ui::button(Rc r, const str& s, int kind, bool on) {
  bool o, p, go = press(r, o, p) && on;
  if (kind == 1) {
    fill(r, fade(t.acc, !on ? .35f : p ? .8f : o ? .9f : 1), 5);
    text(r, s, 13, t.onacc, MID, 600);
  } else {
    if (kind == 0) fill(r, t.field, 5), frame(r, t.edge, 5);
    if (on && (o || p)) fill(r, p ? t.press : t.hover, 5);
    text(r, s, 13, on ? t.text : fade(t.dim, .6f), MID);
  }
  return go;
}
bool Ui::toggle(Rc r, int& v) {
  Rc k{r.x + r.w - 40, r.y + (r.h - 20) / 2, 40, 20};
  bool o, p, go = press(k, o, p, 10);
  if (go) v = !v;
  if (v) fill(k, fade(t.acc, o ? .9f : 1), 10);
  else fill(k, t.field, 10), frame(k, t.dim, 10);
  float d = o ? 14 : 12;
  Rc dot{(v ? k.r() - 10 : k.x + 10) - d / 2, k.y + 10 - d / 2, d, d};
  fill(dot, v ? t.onacc : t.dim, d / 2);
  return go;
}
bool Ui::check(Rc r, const str& s, int& v, int bit) {
  bool o, p, go = press(r, o, p), on = bit ? v & bit : v;
  if (go) on = !on, v = bit ? (on ? v | bit : v & ~bit) : on;
  Rc k{r.x, r.y + (r.h - 18) / 2, 18, 18};
  if (on) {
    fill(k, fade(t.acc, o ? .9f : 1), 4);
    poly({{k.x + 4, k.y + 9.5f}, {k.x + 7.5f, k.y + 13}, {k.x + 14, k.y + 5.5f}}, t.onacc, false, 1.8f);
  } else fill(k, o ? t.hover : t.field, 4), frame(k, t.dim, 4);
  if (!s.empty()) text({r.x + 28, r.y, r.w - 28, r.h}, s, 13.5f, t.text);
  return go;
}
bool Ui::seg(Rc r, const std::vector<str>& names, int& v) {
  bool go = false;
  fill(r, t.field, 6), frame(r, t.edge, 6);
  float w = r.w / float(names.size());
  for (size_t i = 0; i < names.size(); i++) {
    Rc c{r.x + w * float(i), r.y, w, r.h};
    bool o, p;
    if (press(c, o, p) && v != int(i)) v = int(i), go = true;
    Rc k = c.in(3);
    if (v == int(i)) fill(k, t.acc, 4); else if (o) fill(k, p ? t.press : t.hover, 4);
    text(c, names[i], 13, v == int(i) ? t.onacc : t.text, MID, v == int(i) ? 600 : 400);
  }
  return go;
}
bool Ui::step(Rc r, int& v, int lo, int hi, int by, const str& shown) {
  bool o, p, go = false;
  fill(r, t.field, 5), frame(r, t.edge, 5);
  Rc a{r.x, r.y, 30, r.h}, b{r.r() - 30, r.y, 30, r.h};
  auto turn = [&](Rc k) { bool c = press(k, o, p); return c && !reps || p && tick && ++reps; };
  if (turn(a) && v > lo) v = std::max(lo, v - by), go = any = true;
  if (o) fill(a.in(2), p ? t.press : t.hover, 4);
  text(a, L"−", 15, v > lo ? t.text : fade(t.dim, .5f), MID);
  if (turn(b) && v < hi) v = std::min(hi, v + by), go = any = true;
  if (o) fill(b.in(2), p ? t.press : t.hover, 4);
  text(b, L"+", 15, v < hi ? t.text : fade(t.dim, .5f), MID);
  text({r.x + 30, r.y, r.w - 60, r.h}, shown, 13, t.text, MID);
  return go;
}
