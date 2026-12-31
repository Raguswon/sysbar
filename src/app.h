// 各個視窗之間互相叫用的東西。
#pragma once
#include "ui.h"

enum Act { A_PANEL = 1, A_CLEAN, A_TASKS, A_PREF, A_TRAFFIC, A_QUIT, A_BOOT, A_MENU };
extern HWND g_main;
extern HINSTANCE g_inst;
extern bool g_shots;                 // 正在輸出畫面圖片，不開真的視窗
void act(int what);
void later(std::function<void()> f); // 畫完再做（開視窗、跳選單不能在畫到一半時做）
void changed();                      // 設定改了：存檔並套用
void boot(bool logon, bool admin);   // 改自動啟動的設定（會跳權限視窗，所以在背景做）
str bootText();                      // 剛才沒改成功的原因
bool booting();
bool cleaning();
str cleanedText();                   // 剛清完的結果；過一陣子就變空的
HICON appIcon(int px);

struct Cell { int item = 0; str label, value, widest; int level = 0; };  // level：1 偏高 2 太高
Cell cellOf(int item, const Now& n);

void stripSync();                    // 依設定開關、重新定位、重畫
void stripPaint();
void stripDrop();
RECT stripRect();
void stripShot(const str& dir, const Now& n);

void trayAdd();
void trayUpdate();
void trayDrop();
void trayTell(const str& title, const str& body);
void trayShot(const str& dir);

void panelToggle();
void panelOpen();
void panelPaint();
void panelShut();
bool panelIsOpen();
void panelShot(const str& dir);

void prefOpen(int page);             // 0 顯示 1 清理 2 提醒 3 流量 4 一般
void prefPaint();
bool prefItems();                    // 正在看項目清單，要讀全部的數值
void lookSync();                     // 依現在開著的畫面決定要讀多少
void prefShot(const str& dir);
