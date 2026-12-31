// 自己畫的小介面：一塊畫布、幾種元件（按鈕、開關、分段選項、加減、勾選）。每次重畫都從頭跑一遍，狀態很少。
#pragma once
#include "base.h"
#include <d2d1.h>
#include <d2d1helper.h>
#include <dwrite.h>

struct Rc {
  float x = 0, y = 0, w = 0, h = 0;
  float r() const { return x + w; }
  float b() const { return y + h; }
  bool has(float px, float py) const { return px >= x && py >= y && px < r() && py < b(); }
  Rc in(float a) const { return {x + a, y + a, w - 2 * a, h - 2 * a}; }
};
using Color = D2D1_COLOR_F;
inline Color rgb(unsigned v, float a = 1) { return {float(v >> 16 & 255) / 255, float(v >> 8 & 255) / 255, float(v & 255) / 255, a}; }
inline Color fade(Color c, float a) { c.a *= a; return c; }

struct Theme { bool dark; Color bg, card, edge, text, dim, acc, onacc, hover, press, field, warn, bad, up; };
Theme themeApp();
bool darkBar();  // 工作列是深色的嗎

struct Canvas {
  HDC dc = nullptr;
  HBITMAP bm = nullptr;
  HGDIOBJ old = nullptr;
  void* px = nullptr;
  int w = 0, h = 0, id = 0;  // id：每次換新的畫布就不一樣
  void fit(int W, int H);
  void drop();
  ~Canvas() { drop(); }
};

enum { LEFT, MID, RIGHT };
bool drawInit();
void drawBegin(Canvas& c, float scale, Color back);
void drawEnd();
void fill(Rc r, Color c, float round = 0);
void frame(Rc r, Color c, float round = 0, float w = 1);
void stroke(float x1, float y1, float x2, float y2, Color c, float w = 1);
void poly(const std::vector<D2D1_POINT_2F>& p, Color c, bool solid, float w = 1.5f);
void clip(Rc r);
void unclip();
float textWidth(const str& s, float size, int weight = 400);
void text(Rc r, const str& s, float size, Color c, int align = LEFT, int weight = 400, bool wrap = false);
float textHeight(const str& s, float size, float width, int weight = 400);
bool savePng(Canvas& c, const str& path);

struct Ui {
  Theme t;
  float mx = -1e6f, my = -1e6f;
  bool down = false, hit = false, up = false;  // 按著、剛按下、剛放開
  int key = 0;                                 // 這次按的鍵
  int hold = 0, focus = 0, ids = 0;            // 按住的、鍵盤停在的、目前編號
  bool tick = false;                           // 按著不放時，每隔一下再算一次
  int reps = 0;
  bool ring = false, any = false;              // 用鍵盤操作時才畫框；這次有沒有東西被改
  Rc view{-1e6f, -1e6f, 2e6f, 2e6f};           // 看得到的範圍，捲出去的不能按
  std::vector<Rc> spots;                       // 滑過去會變樣子的地方
  int at = -1;
  void spot(Rc r);
  int find() const;
  bool moved() const { return find() != at; }  // 滑鼠底下換了東西，才需要重畫
  void start();
  void finish();
  bool press(Rc r, bool& over, bool& pushed, float round = 4);
  bool button(Rc r, const str& s, int kind = 0, bool on = true);  // 0 一般 1 主要 2 只有字
  bool toggle(Rc r, int& v);
  bool check(Rc r, const str& s, int& v, int bit = 0);
  bool seg(Rc r, const std::vector<str>& names, int& v);
  bool step(Rc r, int& v, int lo, int hi, int by, const str& shown);
};
