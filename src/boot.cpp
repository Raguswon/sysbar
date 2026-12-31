// 開機自動啟動。不安裝、不複製檔案：程式放在哪裡，就從哪裡啟動。
// 一般權限用登錄檔的 Run。要看 CPU 溫度、完整清理記憶體，就改用工作排程器以系統管理員權限啟動，只有設定的時候會問一次。
#include "app.h"
#include <sddl.h>

static const wchar_t* RUN = L"Software\\Microsoft\\Windows\\CurrentVersion\\Run";
str selfPath() { static str p = [] { wchar_t b[2048]; GetModuleFileNameW(nullptr, b, 2048); return str(b); }(); return p; }
static str sys32(const wchar_t* exe) { wchar_t b[MAX_PATH]; GetSystemDirectoryW(b, MAX_PATH); return str(b) + L"\\" + exe; }

static int run(const str& exe, const str& args) {
  str line = L"\"" + exe + L"\" " + args;
  STARTUPINFOW s{sizeof s};
  PROCESS_INFORMATION p{};
  if (!CreateProcessW(exe.c_str(), line.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr, nullptr, &s, &p)) return -1;
  DWORD code = DWORD(-2);
  if (WaitForSingleObject(p.hProcess, 20000) == WAIT_OBJECT_0) GetExitCodeProcess(p.hProcess, &code);
  CloseHandle(p.hThread), CloseHandle(p.hProcess);
  return int(code);
}
static str mySid() {
  HANDLE t;
  BYTE b[256];
  DWORD n;
  str o;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return o;
  wchar_t* s = nullptr;
  if (GetTokenInformation(t, TokenUser, b, sizeof b, &n) && ConvertSidToStringSidW(reinterpret_cast<TOKEN_USER*>(b)->User.Sid, &s)) o = s, LocalFree(s);
  CloseHandle(t);
  return o;
}
static str xml(str s) {
  for (auto [a, b] : {std::pair{L"&", L"&amp;"}, {L"<", L"&lt;"}, {L">", L"&gt;"}})
    for (size_t i = 0; (i = s.find(a, i)) != s.npos; i += wcslen(b)) s.replace(i, 1, b);
  return s;
}

static str bootXml(const str& how, const str& sid) {
  return L"<?xml version=\"1.0\" encoding=\"UTF-16\"?>\r\n<Task version=\"1.2\" xmlns=\"http://schemas.microsoft.com/windows/2004/02/mit/task\">"
          L"<RegistrationInfo><Description>sysbar：工作列上的電腦狀態</Description></RegistrationInfo>"
          L"<Triggers><LogonTrigger><Enabled>" + str(how == L"logon" ? L"true" : L"false") + L"</Enabled><UserId>" + sid + L"</UserId></LogonTrigger></Triggers>"
          L"<Principals><Principal id=\"a\"><UserId>" + sid + L"</UserId><LogonType>InteractiveToken</LogonType><RunLevel>HighestAvailable</RunLevel></Principal></Principals>"
          L"<Settings><MultipleInstancesPolicy>IgnoreNew</MultipleInstancesPolicy><DisallowStartIfOnBatteries>false</DisallowStartIfOnBatteries><StopIfGoingOnBatteries>false</StopIfGoingOnBatteries>"
          L"<ExecutionTimeLimit>PT0S</ExecutionTimeLimit><Priority>6</Priority></Settings>"
          L"<Actions Context=\"a\"><Exec><Command>" + xml(selfPath()) + L"</Command><Arguments>--task</Arguments></Exec></Actions></Task>";
}

// 系統管理員那一半：how 是 off、on（開程式時用）、logon（登入時也自動開）
int bootTask(const str& how, const str& sid) {
  if (!elevated()) return 1;
  if (how == L"off") return run(sys32(L"schtasks.exe"), L"/Delete /TN sysbar /F") ? 1 : 0;
  PSID p = nullptr;
  if (!ConvertStringSidToSidW(sid.c_str(), &p)) return 1;  // 一般權限那邊傳進來的，先確認格式才拿去用
  LocalFree(p);
  str x = bootXml(how, sid);
  wchar_t win[MAX_PATH];  // 暫存檔放在只有系統管理員能寫的地方，別的程式沒機會先動手腳
  GetSystemWindowsDirectoryW(win, MAX_PATH);
  str f = str(win) + L"\\Temp\\sysbar-" + std::to_wstring(GetCurrentProcessId()) + L"-" + std::to_wstring(GetTickCount64()) + L".xml";
  HANDLE h = CreateFileW(f.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_NEW, 0, nullptr);
  if (h == INVALID_HANDLE_VALUE) return 1;
  DWORD n;
  WriteFile(h, L"\xFEFF", 2, &n, nullptr), WriteFile(h, x.data(), DWORD(x.size() * 2), &n, nullptr);
  FlushFileBuffers(h);
  HANDLE keep = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);  // 讀完之前不讓人換掉
  CloseHandle(h);
  int e = run(sys32(L"schtasks.exe"), L"/Create /TN sysbar /XML \"" + f + L"\" /F");
  if (keep != INVALID_HANDLE_VALUE) CloseHandle(keep);
  DeleteFileW(f.c_str());
  return e ? 1 : 0;
}

bool bootHere() { return !_wcsicmp(cf.home.c_str(), selfPath().c_str()); }  // 設定完又搬了資料夾，原本的設定就不算數
bool bootLogon() { return cf.logon && bootHere(); }
bool bootAdmin() { return cf.admin && bootHere(); }
bool bootStart() { return bootAdmin() && run(sys32(L"schtasks.exe"), L"/Run /TN sysbar") == 0; }

str bootSet(bool logon, bool admin) {  // 傳回空的代表成功，不然是要給人看的原因
  str me = selfPath(), low = me;
  for (auto& c : low) c = wchar_t(towlower(c));
  if ((logon || admin) && low.find(L"\\temp\\") != low.npos) return L"請先把 sysbar 解壓縮到固定的資料夾，再打開這個設定。";
  if (admin || cf.admin) {
    str how = !admin ? L"off" : logon ? L"logon" : L"on";
    int e = 1;
    if (elevated()) e = bootTask(how, mySid());
    else {
      str a = L"--boot " + how + L" " + mySid();
      SHELLEXECUTEINFOW x{sizeof x};
      x.fMask = SEE_MASK_NOCLOSEPROCESS | SEE_MASK_NOASYNC, x.lpVerb = L"runas", x.lpFile = me.c_str(), x.lpParameters = a.c_str(), x.nShow = SW_HIDE;
      if (!ShellExecuteExW(&x)) return GetLastError() == ERROR_CANCELLED ? L"剛才沒有同意權限，所以沒有改。" : L"沒辦法跳出權限視窗，沒有改成功。";
      DWORD c = 1;
      if (x.hProcess) WaitForSingleObject(x.hProcess, 30000), GetExitCodeProcess(x.hProcess, &c), CloseHandle(x.hProcess);
      e = int(c);
    }
    if (e && admin) return L"Windows 沒有接受這個設定，沒有改成功。";
  }
  HKEY k;
  if (!RegCreateKeyExW(HKEY_CURRENT_USER, RUN, 0, nullptr, 0, KEY_SET_VALUE, nullptr, &k, nullptr)) {
    str v = L"\"" + me + L"\"";
    if (logon && !admin) RegSetValueExW(k, APP, 0, REG_SZ, reinterpret_cast<const BYTE*>(v.c_str()), DWORD((v.size() + 1) * 2));
    else RegDeleteValueW(k, APP);
    RegCloseKey(k);
  }
  return L"";
}

void bootLock() {  // 有系統管理員權限時，執行中不讓別的程式換掉這個檔案
  if (elevated()) CreateFileW(selfPath().c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
}
