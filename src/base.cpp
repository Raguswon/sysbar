// 共用的小工具、設定、流量紀錄、帶入舊程式的設定。
#include "base.h"
#include <winsafer.h>
#include <cstdarg>
#include <mutex>

str fmt(const wchar_t* f, ...) {
  wchar_t b[2048];
  va_list a;
  va_start(a, f);
  _vsnwprintf(b, 2047, f, a);
  va_end(a);
  b[2047] = 0;
  return b;
}
str wide(const std::string& s) {
  int n = MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0);
  str o(n, 0);
  MultiByteToWideChar(CP_UTF8, 0, s.data(), int(s.size()), o.data(), n);
  return o;
}
std::string utf8(const str& s) {
  int n = WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), nullptr, 0, nullptr, nullptr);
  std::string o(n, 0);
  WideCharToMultiByte(CP_UTF8, 0, s.data(), int(s.size()), o.data(), n, nullptr, nullptr);
  return o;
}
str known(REFKNOWNFOLDERID id) {
  wchar_t* p = nullptr;
  str o;
  if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) o = p;
  CoTaskMemFree(p);
  return o;
}
bool elevated() {
  static bool v = [] {
    HANDLE t;
    TOKEN_ELEVATION e{};
    DWORD n;
    if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &t)) return false;
    GetTokenInformation(t, TokenElevation, &e, sizeof e, &n);
    CloseHandle(t);
    return e.TokenIsElevated != 0;
  }();
  return v;
}

// 一般權限的身分：拿掉系統管理員，完整性降到「中」
static HANDLE plain() {
  static HANDLE t = [] {
    HANDLE me = nullptr, low = nullptr;
    SAFER_LEVEL_HANDLE lv = nullptr;
    if (!elevated() || !SaferCreateLevel(SAFER_SCOPEID_USER, SAFER_LEVELID_NORMALUSER, SAFER_LEVEL_OPEN, &lv, nullptr)) return low;
    if (OpenProcessToken(GetCurrentProcess(), TOKEN_ALL_ACCESS, &me) && SaferComputeTokenFromLevel(lv, me, &low, 0, nullptr)) {
      SID_IDENTIFIER_AUTHORITY a = SECURITY_MANDATORY_LABEL_AUTHORITY;
      PSID sid = nullptr;
      AllocateAndInitializeSid(&a, 1, SECURITY_MANDATORY_MEDIUM_RID, 0, 0, 0, 0, 0, 0, 0, &sid);
      TOKEN_MANDATORY_LABEL l{{sid, SE_GROUP_INTEGRITY}};
      SetTokenInformation(low, TokenIntegrityLevel, &l, sizeof l + GetLengthSid(sid));
      FreeSid(sid);
    }
    if (me) CloseHandle(me);
    SaferCloseLevel(lv);
    return low;
  }();
  return t;
}
AsUser::AsUser() { on = plain() && ImpersonateLoggedOnUser(plain()); }
AsUser::~AsUser() { if (on) RevertToSelf(); }

bool readFile(const str& path, std::string& out) {
  AsUser me;
  HANDLE f = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  LARGE_INTEGER n{};
  GetFileSizeEx(f, &n);
  out.assign(size_t(std::min<LONGLONG>(n.QuadPart, 16 << 20)), 0);
  DWORD got = 0;
  bool ok = ReadFile(f, out.data(), DWORD(out.size()), &got, nullptr);
  out.resize(got);
  CloseHandle(f);
  if (out.rfind("\xEF\xBB\xBF", 0) == 0) out.erase(0, 3);
  return ok;
}
bool writeFile(const str& path, const std::string& text) {
  AsUser me;
  str side = path + L".new";
  HANDLE f = CreateFileW(side.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr);
  if (f == INVALID_HANDLE_VALUE) return false;
  DWORD n = 0;
  bool ok = WriteFile(f, text.data(), DWORD(text.size()), &n, nullptr) && n == text.size() && FlushFileBuffers(f);
  CloseHandle(f);
  return ok && MoveFileExW(side.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING);
}
static str testDir() {
  wchar_t b[MAX_PATH] = L"";
  return !elevated() && GetEnvironmentVariableW(L"SYSBAR_DATA", b, MAX_PATH) ? str(b) : str();
}
str testTag() { str d = testDir(); return d.empty() ? d : fmt(L"-%zx", std::hash<str>{}(d)); }
str dataDir() {
  static str d = [] {
    if (str t = testDir(); !t.empty()) return t;
    str p = selfPath();
    p.erase(p.find_last_of(L'\\'));
    AsUser me;
    HANDLE h = CreateFileW((p + L"\\sysbar.test").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (h != INVALID_HANDLE_VALUE) { CloseHandle(h); return p; }  // 免安裝：設定就放在程式旁邊，整個資料夾可以帶著走
    p = known(FOLDERID_RoamingAppData) + L"\\sysbar";           // 旁邊不能寫的時候（例如 Program Files）才放這裡
    CreateDirectoryW(p.c_str(), nullptr);
    return p;
  }();
  return d;
}

str sizeText(u64 b) {
  double v = double(b) / 1024;
  const wchar_t* u[] = {L"KB", L"MB", L"GB", L"TB"};
  int i = 0;
  while (v >= 999.5 && i < 3) v /= 1024, i++;
  return fmt(i && v < 99.95 ? L"%.1f %ls" : L"%.0f %ls", v, u[i]);
}
str speedText(double b) {
  double v = cf.bits ? b * 8 / 1000 : b / 1024, step = cf.bits ? 1000 : 1024;
  const wchar_t *big[] = {L"KB/s", L"MB/s", L"GB/s"}, *bit[] = {L"Kb/s", L"Mb/s", L"Gb/s"};
  int i = 0;
  while (v >= 999.5 && i < 2) v /= step, i++;
  return fmt(v < 99.95 ? L"%.1f %ls" : L"%.0f %ls", v, (cf.bits ? bit : big)[i]);
}

// ───────── 項目和設定 ─────────
const ItemInfo ITEM[ITEMS] = {
    {L"net", L"總網速", L"↑↓"}, {L"down", L"下載速度", L"↓"}, {L"up", L"上傳速度", L"↑"},
    {L"cpu", L"CPU 用量", L"CPU"}, {L"cputemp", L"CPU 溫度", L"CPU"}, {L"cpufreq", L"CPU 時脈", L"時脈"},
    {L"mem", L"記憶體用量", L"記憶體"}, {L"gpu", L"顯示卡用量", L"顯示卡"}, {L"gputemp", L"顯示卡溫度", L"顯示卡"},
    {L"disk", L"硬碟忙碌程度", L"硬碟"}, {L"disktemp", L"硬碟溫度", L"硬碟"}, {L"today", L"今天的流量", L"今天"}};

Conf cf;
Conf::Conf() {
  for (int i = 0; i < ITEMS; i++) order[i] = i, on[i] = i == NET || i == CPU || i == MEM || i == CPUT, text[i] = ITEM[i].label;
}

struct Field { const char* key; int* v; int lo, hi; };
static std::vector<Field> fields(Conf& c) {
  return {{"strip", &c.strip, 0, 1}, {"rows", &c.rows, 1, 2}, {"font", &c.font, 7, 14}, {"bold", &c.bold, 0, 1}, {"color", &c.color, 0, 3},
          {"left", &c.left, 0, 1}, {"shift", &c.shift, -2000, 2000}, {"bits", &c.bits, 0, 1}, {"label", &c.label, 0, 1},
          {"floating", &c.floating, 0, 1}, {"fx", &c.fx, -99999, 99999}, {"fy", &c.fy, -99999, 99999}, {"fpass", &c.fpass, 0, 1},
          {"tray", &c.tray, 0, 2}, {"every", &c.every, 1, 10}, {"click2", &c.click2, 0, 1},
          {"clean", &c.clean, 1, 255}, {"auto", &c.autoOn, 0, 1}, {"auto_at", &c.autoAt, 50, 98}, {"timer", &c.timeOn, 0, 1}, {"timer_min", &c.timeMin, 5, 1440},
          {"polite", &c.polite, 0, 1}, {"tell", &c.tell, 0, 1}, {"hotkey", &c.hotkey, 0, 0xFFFF}, {"middle", &c.middle, 0, 1},
          {"a_mem", &c.aMem, 0, 1}, {"a_mem_at", &c.aMemAt, 50, 99}, {"a_cpu", &c.aCpu, 0, 1}, {"a_cpu_at", &c.aCpuAt, 50, 110},
          {"a_gpu", &c.aGpu, 0, 1}, {"a_gpu_at", &c.aGpuAt, 50, 110}, {"a_day", &c.aDay, 0, 1}, {"a_day_at", &c.aDayAt, 1, 9999},
          {"logon", &c.logon, 0, 1}, {"admin", &c.admin, 0, 1}, {"nag", &c.nag, 0, 1}};
}

static std::map<std::string, std::string> pairs(const std::string& t) {  // key = value，一行一個
  std::map<std::string, std::string> m;
  for (size_t i = 0; i < t.size();) {
    size_t e = t.find('\n', i);
    if (e == t.npos) e = t.size();
    std::string l = t.substr(i, e - i);
    i = e + 1;
    size_t q = l.find('=');
    if (q == l.npos) continue;
    auto trim = [](std::string s) {
      size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
      return a == s.npos ? std::string() : s.substr(a, b - a + 1);
    };
    m.emplace(trim(l.substr(0, q)), trim(l.substr(q + 1)));
  }
  return m;
}
static int num(const std::string& s, int other) {
  char* e;
  long v = strtol(s.c_str(), &e, 10);
  return e == s.c_str() ? other : int(v);
}

bool confLoad() {
  std::string t;
  if (!readFile(dataDir() + L"\\config.ini", t)) return false;
  auto m = pairs(t);
  Conf c;
  for (auto& f : fields(c)) if (m.count(f.key)) *f.v = std::clamp(num(m[f.key], *f.v), f.lo, f.hi);
  if (m.count("items")) {  // 「net,cputemp」：前面的先排，沒寫到的關掉
    std::vector<int> seen;
    std::string s = m["items"] + ",";
    for (size_t i = 0, e; (e = s.find(',', i)) != s.npos; i = e + 1) {
      str k = wide(s.substr(i, e - i));
      bool on = !k.empty() && k[0] != '-';
      if (!on && !k.empty()) k.erase(0, 1);
      for (int n = 0; n < ITEMS; n++) if (k == ITEM[n].key && std::find(seen.begin(), seen.end(), n) == seen.end()) seen.push_back(n), c.on[n] = on;
    }
    for (int n = 0; n < ITEMS; n++) if (std::find(seen.begin(), seen.end(), n) == seen.end()) seen.push_back(n), c.on[n] = 0;
    std::copy(seen.begin(), seen.end(), c.order);
  }
  for (int n = 0; n < ITEMS; n++) {
    auto k = "label_" + utf8(ITEM[n].key);
    if (m.count(k)) c.text[n] = wide(m[k]).substr(0, 24);
  }
  if (m.count("adapter")) c.adapter = wide(m["adapter"]);
  if (m.count("home")) c.home = wide(m["home"]);
  cf = c;
  return true;
}
void confSave() {
  std::string o;
  for (auto& f : fields(cf)) o += std::string(f.key) + " = " + std::to_string(*f.v) + "\n";
  o += "items = ";
  for (int i = 0; i < ITEMS; i++) o += (i ? "," : "") + std::string(cf.on[cf.order[i]] ? "" : "-") + utf8(ITEM[cf.order[i]].key);
  o += "\nadapter = " + utf8(cf.adapter) + "\nhome = " + utf8(cf.home) + "\n";
  for (int n = 0; n < ITEMS; n++) o += "label_" + utf8(ITEM[n].key) + " = " + utf8(cf.text[n]) + "\n";
  writeFile(dataDir() + L"\\config.ini", o);
}

// ───────── 流量紀錄：一天一行 ─────────
static std::mutex dl;
static std::map<int, Day> days;
static bool dirty = false;
static ULONGLONG saved = 0;

int today() {
  SYSTEMTIME t;
  GetLocalTime(&t);
  return t.wYear * 10000 + t.wMonth * 100 + t.wDay;
}
void daysLoad() {
  std::string t;
  if (!readFile(dataDir() + L"\\traffic.csv", t)) return;
  std::lock_guard g(dl);
  for (size_t i = 0; i < t.size();) {
    size_t e = t.find('\n', i);
    if (e == t.npos) e = t.size();
    int y, m, d;
    unsigned long long up, down;
    if (sscanf(t.substr(i, e - i).c_str(), "%d-%d-%d,%llu,%llu", &y, &m, &d, &up, &down) == 5) days[y * 10000 + m * 100 + d] = {up, down};
    i = e + 1;
  }
}
void daysSave(bool force) {
  std::string o = "date,up_bytes,down_bytes\n";
  {
    std::lock_guard g(dl);
    ULONGLONG t = GetTickCount64();
    if (!dirty || !force && t - saved < 60000) return;
    saved = t, dirty = false;
    for (auto& [k, d] : days) o += utf8(fmt(L"%04d-%02d-%02d,%llu,%llu\n", k / 10000, k / 100 % 100, k % 100, d.up, d.down));
  }
  if (!writeFile(dataDir() + L"\\traffic.csv", o)) dirty = true;
}
void dayAdd(u64 up, u64 down) {
  if (!up && !down) return;
  int k = today();
  std::lock_guard g(dl);
  auto& d = days[k];
  d.up += up, d.down += down, dirty = true;
}
Day dayToday() {
  int k = today();
  std::lock_guard g(dl);
  auto i = days.find(k);
  return i == days.end() ? Day{} : i->second;
}
std::map<int, Day> daysAll() { std::lock_guard g(dl); return days; }

// ───────── 帶入舊程式的設定 ─────────
int importOld() {
  str old = known(FOLDERID_RoamingAppData);
  std::string t;
  const str tm[] = {old + L"\\TrafficMonitor", known(FOLDERID_ProgramFilesX86) + L"\\TrafficMonitor", known(FOLDERID_ProgramFiles) + L"\\TrafficMonitor"};
  for (auto& dir : tm) {
    if (!readFile(dir + L"\\config.ini", t)) continue;
    size_t a = t.find("[task_bar]"), b = a == t.npos ? a : t.find("\n[", a + 1);
    if (a != t.npos) {
      auto m = pairs(t.substr(a, b == t.npos ? b : b - a));
      static const int BIT[] = {UP, DOWN, CPU, MEM, GPU, CPUT, GPUT, DISKT, -1, DISK, NET, CPUF, TODAY};  // 它存的是一個位元一個項目
      int bits = num(m["tbar_display_item"], 0);
      if (bits) {
        for (int& x : cf.on) x = 0;
        for (int i = 0; i < 13; i++) if (bits >> i & 1 && BIT[i] >= 0) cf.on[BIT[i]] = 1;
      }
      if (m.count("unit_byte")) cf.bits = m["unit_byte"] != "true";
      if (m.count("font_size")) cf.font = std::clamp(num(m["font_size"], 9), 7, 14);
      if (m.count("horizontal_arrange")) cf.rows = m["horizontal_arrange"] == "true" ? 1 : 2;
      if (m.count("task_bar_wnd_on_left")) cf.left = m["task_bar_wnd_on_left"] == "true";
    }
    break;
  }
  if (readFile(old + L"\\Henry++\\Mem Reduct\\memreduct.ini", t)) {
    auto m = pairs(t);
    cf.autoOn = m["AutoreductEnable"] == "true", cf.autoAt = std::clamp(num(m["AutoreductValue"], cf.autoAt), 50, 98);
    cf.timeOn = m["AutoreductIntervalEnable"] == "true", cf.timeMin = std::clamp(num(m["AutoreductIntervalValue"], cf.timeMin), 5, 1440);
    if (m.count("BalloonCleanResults")) cf.tell = m["BalloonCleanResults"] == "true";
  }
  int got = 0;
  for (auto& dir : tm) {  // 新版的紀錄在 AppData，舊版的留在程式資料夾，兩邊都要看
    if (!readFile(dir + L"\\history_traffic.dat", t)) continue;
    std::lock_guard g(dl);
    for (size_t i = 0; i < t.size();) {
      size_t e = t.find('\n', i);
      if (e == t.npos) e = t.size();
      int y, m, d;
      unsigned long long up, down;
      if (sscanf(t.substr(i, e - i).c_str(), "%d/%d/%d %llu/%llu", &y, &m, &d, &up, &down) == 5 && y > 2000 && m >= 1 && m <= 12 && d >= 1 && d <= 31) {
        auto& x = days[y * 10000 + m * 100 + d];
        x.up = std::max<u64>(x.up, up * 1024), x.down = std::max<u64>(x.down, down * 1024), got++;  // 同一天兩邊都有就取大的，不會算兩次
      }
      i = e + 1;
    }
    dirty = got > 0;
  }
  return got;
}
