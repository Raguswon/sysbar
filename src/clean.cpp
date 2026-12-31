// 清理記憶體。大部分項目 Windows 只讓系統管理員做；權限不夠時，能清的只有自己開的程式。
#include "base.h"
#include <psapi.h>
#include <tlhelp32.h>

namespace {
using NtSet = LONG(WINAPI*)(int, void*, ULONG);
NtSet ntSet() {
  static auto f = reinterpret_cast<NtSet>(reinterpret_cast<void*>(GetProcAddress(GetModuleHandleW(L"ntdll.dll"), "NtSetSystemInformation")));
  return f;
}
void allow(const wchar_t* name) {
  HANDLE t;
  if (!OpenProcessToken(GetCurrentProcess(), TOKEN_ADJUST_PRIVILEGES, &t)) return;
  TOKEN_PRIVILEGES p{1, {{{}, SE_PRIVILEGE_ENABLED}}};
  if (LookupPrivilegeValueW(nullptr, name, &p.Privileges[0].Luid)) AdjustTokenPrivileges(t, FALSE, &p, 0, nullptr, nullptr);
  CloseHandle(t);
}
bool list(int cmd) { return ntSet() && !ntSet()(80, &cmd, sizeof cmd); }  // SystemMemoryListInformation
u64 used() {
  MEMORYSTATUSEX m{sizeof m};
  GlobalMemoryStatusEx(&m);
  return m.ullTotalPhys - m.ullAvailPhys;
}
void flushDisks() {
  wchar_t all[512];
  if (!GetLogicalDriveStringsW(511, all)) return;
  for (wchar_t* p = all; *p; p += wcslen(p) + 1) {
    if (GetDriveTypeW(p) != DRIVE_FIXED) continue;
    HANDLE h = CreateFileW(fmt(L"\\\\.\\%lc:", p[0]).c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
    if (h != INVALID_HANDLE_VALUE) FlushFileBuffers(h), CloseHandle(h);
  }
}
void mine() {  // 一般權限：只清得到自己開的程式
  if (!testTag().empty()) { EmptyWorkingSet(GetCurrentProcess()); return; }  // 測試時不要動到別人
  HANDLE s = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
  PROCESSENTRY32W e{sizeof e};
  for (BOOL ok = Process32FirstW(s, &e); ok; ok = Process32NextW(s, &e))
    if (HANDLE h = OpenProcess(PROCESS_SET_QUOTA | PROCESS_QUERY_LIMITED_INFORMATION, FALSE, e.th32ProcessID)) EmptyWorkingSet(h), CloseHandle(h);
  CloseHandle(s);
}
}  // namespace

Cleaned cleanNow(int mask) {
  Cleaned r;
  ULONGLONG t = GetTickCount64();
  r.before = used(), r.full = elevated();
  if (!r.full) {
    if (mask & C_WORK) mine(); else r.failed++;
  } else {
    allow(L"SeProfileSingleProcessPrivilege"), allow(L"SeIncreaseQuotaPrivilege");
    if (mask & C_WORK) r.failed += !list(2);
    if (mask & C_FILE) r.failed += !SetSystemFileCacheSize(SIZE_T(-1), SIZE_T(-1), 0);
    if (mask & C_VOLUME) flushDisks();
    if (mask & C_MODIFIED) r.failed += !list(3);
    if (mask & C_STANDBY) r.failed += !list(4);
    else if (mask & C_LOW) r.failed += !list(5);
    if (mask & C_REG) r.failed += !ntSet() || ntSet()(155, nullptr, 0);
    if (mask & C_MERGE) {
      struct { HANDLE h; ULONG_PTR pages; ULONG flags; } m{};
      r.failed += !ntSet() || ntSet()(130, &m, sizeof m);
    }
  }
  r.after = used(), r.ms = DWORD(GetTickCount64() - t);
  return r;
}

bool busyFull() {
  QUERY_USER_NOTIFICATION_STATE s;
  if (!testTag().empty()) return GetEnvironmentVariableW(L"SYSBAR_BUSY", nullptr, 0) > 0;  // 測試用的桌面看不到真正的狀態
  if (FAILED(SHQueryUserNotificationState(&s))) return false;
  return s == QUNS_BUSY || s == QUNS_RUNNING_D3D_FULL_SCREEN || s == QUNS_PRESENTATION_MODE;
}
