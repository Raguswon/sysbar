# sysbar

工作列上的電腦狀態 + 清理記憶體。一個 0.4 MB 的執行檔，免安裝。

![面板](docs/panel.png)

## 開始用

1. [下載 `sysbar.exe`](https://github.com/Raguswon/sysbar/releases/latest/download/sysbar.exe)，放到你想放的資料夾（之後不要搬），點兩下。
2. 面板跳出來，在「開機自動啟動」按**打開**，Windows 問的時候選**是**。

這樣以後開機就會自己打開，不會再問。在 Windows 11 上測過；Windows 10 應該也能用，但還沒試過。

這個程式沒有買數位簽章，第一次開的時候 Windows 可能會擋下來，說「已保護您的電腦」。確定是從這裡下載的，就按「其他資訊 → 仍要執行」；不放心的話可以[自己編譯](#自己編譯)。

設定（`config.ini`）和流量紀錄（`traffic.csv`）就放在 `sysbar.exe` 旁邊，整個資料夾可以帶著走。
第一次開的時候，會自動帶入 TrafficMonitor 和 Mem Reduct 的設定、流量紀錄。

## 怎麼操作

| 動作 | 結果 |
| --- | --- |
| 點一下工作列上的數字或圖示 | 打開面板 |
| 連點兩下 | 工作管理員 |
| 按滑鼠中鍵 | 清理記憶體 |
| 按右鍵 | 選單（設定、流量紀錄、結束） |

![工作列](docs/strip.png)

- **可以顯示**：網速、CPU 用量／溫度／時脈、記憶體、顯示卡用量／溫度、硬碟忙碌程度／溫度、今天的流量。要哪些、順序、名稱、顏色、字的大小都能改；也可以換成能拖著走的浮動小視窗。
- **清理記憶體**：手動、用太多時、每隔一段時間、快速鍵。玩全螢幕遊戲時不會自動清。
- **提醒**：記憶體快滿、CPU 或顯示卡太熱、今天流量超過。

清理記憶體是把暫時沒用到的部分先放掉，數字會馬上變低；但之後再用到那些程式時要重新讀取，會頓一下。平常不需要一直清。

## 系統管理員權限

Windows 規定，看 CPU 溫度和完整清理記憶體都要系統管理員權限。沒有的話其他功能照常，CPU 溫度會顯示「—」，清理只清得到你自己開的程式。

- 不安裝驅動程式，只用 Windows 內建的介面。CPU 溫度讀的是 Intel 的散熱管理驅動，或 Lenovo 筆電內建的資訊；其他電腦可能讀不到。
- 自動啟動用的是 Windows 的「工作排程器」。`sysbar.exe` 放在一般資料夾時，中毒的電腦有可能把它換掉再拿到權限；在意的話放進 `C:\Program Files\sysbar`，設定會改存在 `%APPDATA%\sysbar`。

## 不用了、換位置

「設定 → 一般」關掉兩個開關，按右鍵選「結束」，再把資料夾刪掉，電腦裡不會留下東西。
要換位置也是先關掉，搬好之後再打開一次。

## 自己編譯

需要 GCC，例如 [w64devkit](https://github.com/skeeto/w64devkit)（解壓縮後把 `bin` 加進 PATH）。然後執行 `build.cmd`。

- `src\` 程式，C++17，沒有用到別的套件。
- `tests\` 測試：`python tests\run.py`。在看不到的桌面上跑，不會跳視窗，也不會動到開機設定。
- 給腳本用：`sysbar.exe --report` 印出目前的數值，`--clean` 清理記憶體。

## 授權

[MIT](LICENSE)。想法來自 [TrafficMonitor](https://github.com/zhongyang219/TrafficMonitor) 和 [Mem Reduct](https://github.com/henrypp/memreduct)，程式是重新寫的，沒有用到它們的程式碼。

編好的 `sysbar.exe` 裡有 GCC 和 MinGW-w64 的執行階段函式庫，授權文字放在 [`licenses`](licenses) 資料夾。
