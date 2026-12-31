// 讀數值。全部在自己的執行緒做，畫面不會被卡住；只用 Windows 內建的介面，不安裝驅動程式。
#include "base.h"
#include <ws2tcpip.h>
#include <iphlpapi.h>
#include <netioapi.h>
#include <psapi.h>
#include <winioctl.h>
#include <mutex>
#include <thread>

namespace {

double seconds() {
  static LARGE_INTEGER f = [] { LARGE_INTEGER x; QueryPerformanceFrequency(&x); return x; }();
  LARGE_INTEGER c;
  QueryPerformanceCounter(&c);
  return double(c.QuadPart) / double(f.QuadPart);
}

template <class F> F sys(const wchar_t* dll, const char* name) {
  HMODULE m = LoadLibraryExW(dll, nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
  return m ? reinterpret_cast<F>(reinterpret_cast<void*>(GetProcAddress(m, name))) : nullptr;
}

// ───────── CPU ─────────
struct Cpu {
  u64 idle = 0, all = 0;

  float load() {
    FILETIME i, k, u;
    if (!GetSystemTimes(&i, &k, &u)) return 0;
    auto v = [](FILETIME t) { return u64(t.dwHighDateTime) << 32 | t.dwLowDateTime; };
    u64 a = v(k) + v(u), b = v(i), da = a - all, db = b - idle;
    bool first = !all;
    all = a, idle = b;
    return first || !da ? 0 : float(std::clamp(100.0 * (1 - double(db) / double(da)), 0.0, 100.0));
  }
  // 目前的時脈：基本時脈 × 實際效能百分比，跟工作管理員同一種算法。直接讀計數器；透過 PDH 的話第一次要載入一大堆東西，會卡住半秒以上
  struct Want { GUID set; ULONG status, size, counter, instance, index, zero; wchar_t name[8]; };
  HANDLE q = nullptr;
  bool off = false;
  double asked = -100;
  u64 work = 0, base = 0;
  float ghz(double t) {
    static auto open = sys<ULONG(WINAPI*)(const wchar_t*, HANDLE*)>(L"advapi32.dll", "PerfOpenQueryHandle");
    static auto add = sys<ULONG(WINAPI*)(HANDLE, void*, DWORD)>(L"advapi32.dll", "PerfAddCounters");
    static auto read = sys<ULONG(WINAPI*)(HANDLE, void*, DWORD, DWORD*)>(L"advapi32.dll", "PerfQueryCounterData");
    if (!q && !off) {
      Want w{{0xB4FC721A, 0x0378, 0x476F, {0x89, 0xBA, 0xA5, 0xA7, 0x9F, 0x81, 0x0B, 0x36}}, 0, sizeof w, 0xFFFFFFFF, 0xFFFFFFFF, 0, 0, L"_Total"};  // Processor Information
      off = !open || !add || !read || open(nullptr, &q) || add(q, &w, sizeof w) || w.status;
    }
    BYTE b[4096];
    DWORD n = 0;
    if (off || read(q, b, sizeof b, &n)) return NAN;
    auto at = [&](size_t i) { ULONG v = 0; if (i + 4 <= std::min<size_t>(n, sizeof b)) memcpy(&v, b + i, 4); return v; };
    u64 mhz = 0, w = 0, d = 0;
    size_t count = at(68), p = 64 + size_t(at(64));  // 48 位元組的開頭、16 的區塊開頭，接著是欄位編號表，再來一個欄位一塊
    for (size_t i = 0; i < count && p + 8 <= n; i++) {
      ULONG id = at(72 + i * 4), step = at(p + 4);
      u64 v = at(p + 8) | (at(p) == 8 ? u64(at(p + 12)) << 32 : 0);
      if (id == 17) mhz = v; else if (id == 24) w = v; else if (id == 25) d = v;  // Processor Frequency、% Processor Performance 和它的分母
      if (!step) break;
      p += step;
    }
    bool skip = t - asked > 12 || d <= base || w < work;  // 停了一陣子沒讀，第一次會是整段的平均，不能用
    float v = skip ? NAN : float(double(w - work) / double(d - base) / 100 * double(mhz) / 1000);
    asked = t, work = w, base = d;
    return v;
  }
} cpu;

// ───────── CPU 溫度：Intel 的散熱管理驅動，或 Lenovo 筆電內建的介面（都要系統管理員權限） ─────────
struct Heat {
  struct Head { ULONG size, provider, version, link; u64 time; GUID guid; ULONG ctx, flags; };
  struct All { Head h; ULONG data, count, names, inst[2]; };
  using Open = ULONG(WINAPI*)(const GUID*, ULONG, HANDLE*);
  using Close = ULONG(WINAPI*)(HANDLE);
  using Query = ULONG(WINAPI*)(HANDLE, ULONG*, void*);
  using Exec = ULONG(WINAPI*)(HANDLE, const wchar_t*, ULONG, ULONG, void*, ULONG*, void*);
  Open open = sys<Open>(L"advapi32.dll", "WmiOpenBlock");
  Close close = sys<Close>(L"advapi32.dll", "WmiCloseBlock");
  Query query = sys<Query>(L"advapi32.dll", "WmiQueryAllDataW");
  Exec exec = sys<Exec>(L"advapi32.dll", "WmiExecuteMethodW");
  static constexpr GUID ESIF = {0xAB27DB29, 0xDB25, 0x42E6, {0xA3, 0xE7, 0x28, 0xBD, 0x46, 0xBD, 0xB9, 0x99}};
  static constexpr GUID LENOVO = {0x887B54E3, 0xDDDC, 0x4B2C, {0x8B, 0x88, 0x68, 0xA2, 0x6A, 0x88, 0x35, 0xD0}};
  HANDLE esif = nullptr, leno = nullptr;
  str inst;
  bool tried = false;
  int from = 0;  // 1 Intel 2 Lenovo
  std::vector<BYTE> buf;

  struct Row { str name; std::vector<ULONG> v; };
  std::vector<Row> rows(HANDLE h, ULONG* err = nullptr) {
    std::vector<Row> out;
    if (!h || !query) return out;
    if (buf.size() < 4096) buf.resize(4096);
    ULONG n = ULONG(buf.size()), e = query(h, &n, buf.data());
    if (e == ERROR_INSUFFICIENT_BUFFER) buf.resize(n), e = query(h, &n, buf.data());
    if (err) *err = e;
    if (e) return out;
    for (size_t at = 0; at + sizeof(All) <= n;) {
      BYTE* p = buf.data() + at;
      auto* a = reinterpret_cast<All*>(p);
      size_t left = n - at;
      bool fixed = a->h.flags & 0x10;
      for (ULONG i = 0; i < a->count && i < 64; i++) {
        size_t off, len;
        if (fixed) len = a->inst[0], off = a->data + size_t(i) * ((len + 7) & ~size_t(7));
        else {
          size_t spot = offsetof(All, inst) + size_t(i) * 8;
          if (spot + 8 > left) break;
          off = *reinterpret_cast<ULONG*>(p + spot), len = *reinterpret_cast<ULONG*>(p + spot + 4);
        }
        if (off + len > left) break;
        Row r;
        r.v.resize(len / 4);
        memcpy(r.v.data(), p + off, r.v.size() * 4);
        size_t where = a->names + size_t(i) * 4;
        if (a->names && where + 4 <= left) {
          size_t s = *reinterpret_cast<ULONG*>(p + where);
          if (s + 2 <= left) {
            size_t c = *reinterpret_cast<USHORT*>(p + s);
            if (s + 2 + c <= left) r.name.assign(reinterpret_cast<wchar_t*>(p + s + 2), c / 2);
          }
        }
        out.push_back(std::move(r));
      }
      if (!a->h.link) break;
      at += a->h.link;
    }
    return out;
  }
  static float celsius(ULONG v) { return v > 2000 ? float(v) / 10 - 273.15f : float(v); }  // 有的機型給十分之一 K，有的直接給 °C
  float intel() {
    float best = NAN;
    for (auto& r : rows(esif)) {
      if (r.v.empty() || r.name.rfind(L"PCI\\VEN_8086", 0) != 0) continue;  // 處理器自己；其他的是主機板上的感溫點
      float c = celsius(r.v[0]);
      if (c > 5 && c < 125) best = std::isnan(best) ? c : std::max(best, c);
    }
    return best;
  }
  float lenovo() {
    if (!leno || inst.empty() || !exec) return NAN;
    ULONG out[4] = {}, n = sizeof out;
    if (exec(leno, inst.c_str(), 18, 0, nullptr, &n, out) || n < 4) return NAN;
    return out[0] > 5 && out[0] < 125 ? float(out[0]) : NAN;
  }
  float read() {
    if (!tried) {
      tried = true;
      if (!open || open(&ESIF, 1, &esif)) esif = nullptr;
      if (!open || open(&LENOVO, 0x11, &leno)) leno = nullptr;
      if (leno) for (auto& r : rows(leno)) if (inst.empty()) inst = r.name;
      if (!std::isnan(intel())) from = 1;
      else if (!std::isnan(lenovo())) from = 2;
    }
    return from == 1 ? intel() : from == 2 ? lenovo() : NAN;
  }
} heat;

// ───────── 網路：真正的網路卡加起來，VPN、虛擬網卡不重複算 ─────────
struct Net {
  struct Card { NET_LUID id; u64 in = 0, out = 0; bool seen = false; };
  std::vector<Card> cards;
  double listed = -100;
  std::atomic<bool> again{false};
  std::mutex m;
  str only;  // 指定的網路卡；設定在畫面那邊改，這裡留一份自己的

  static bool real(const MIB_IF_ROW2& r) {
    return r.InterfaceAndOperStatusFlags.HardwareInterface && !r.InterfaceAndOperStatusFlags.FilterInterface && r.Type != IF_TYPE_SOFTWARE_LOOPBACK;
  }
  static str guid(const GUID& g) { wchar_t b[40]; StringFromGUID2(g, b, 40); return b; }

  void list(double t) {
    if (!again.exchange(false) && t - listed < 10) return;
    listed = t;
    str pick;
    { std::lock_guard g(m); pick = only; }
    PMIB_IF_TABLE2 tab = nullptr;
    if (GetIfTable2Ex(MIB_IF_TABLE_LEVEL(2), &tab)) return;  // 2：不含統計，比較快
    std::vector<Card> now;
    for (ULONG i = 0; i < tab->NumEntries; i++) {
      auto& r = tab->Table[i];
      if (pick.empty() ? !real(r) || r.OperStatus != IfOperStatusUp : guid(r.InterfaceGuid) != pick) continue;
      Card c{r.InterfaceLuid};
      for (auto& o : cards) if (o.id.Value == c.id.Value) c = o;
      now.push_back(c);
    }
    FreeMibTable(tab);
    cards = std::move(now);
  }
  void read(double t, u64& up, u64& down) {
    list(t);
    up = down = 0;
    for (auto& c : cards) {
      MIB_IF_ROW2 r{};
      r.InterfaceLuid = c.id;
      if (GetIfEntry2(&r)) { listed = -100; continue; }
      if (c.seen && r.InOctets >= c.in && r.OutOctets >= c.out) down += r.InOctets - c.in, up += r.OutOctets - c.out;
      c.in = r.InOctets, c.out = r.OutOctets, c.seen = true;
    }
  }
} net;

// ───────── 顯示卡：直接問 Windows 的顯示核心，不會為了看數字把休眠的獨立顯卡叫醒去跑東西 ─────────
struct Gpus {
  struct Info { UINT32 h; LUID luid; ULONG sources; BOOL precise; };
  struct Enum { ULONG n; Info* list; };
  struct Ask { UINT32 h; UINT type; void* data; UINT size; };
  struct Perf { UINT32 phys; u64 a[5]; ULONG fan, power, temp; UCHAR over; };
  struct Reg { wchar_t name[260], bios[260], dac[260], chip[260]; };
  struct Stat { UINT type; LUID luid; HANDLE proc; union { ULONG count[3]; u64 running; BYTE raw[776]; } r; UINT32 id, pad; };
  static_assert(sizeof(Stat) == 808);
  using FEnum = LONG(WINAPI*)(Enum*);
  using FAsk = LONG(WINAPI*)(Ask*);
  using FStat = LONG(WINAPI*)(Stat*);
  using FClose = LONG(WINAPI*)(UINT32*);
  FEnum en = sys<FEnum>(L"gdi32.dll", "D3DKMTEnumAdapters2");
  FAsk ask = sys<FAsk>(L"gdi32.dll", "D3DKMTQueryAdapterInfo");
  FStat stat = sys<FStat>(L"gdi32.dll", "D3DKMTQueryStatistics");
  FClose shut = sys<FClose>(L"gdi32.dll", "D3DKMTCloseAdapter");
  struct Card { UINT32 h; LUID luid; GpuNow now; ULONG nodes; std::vector<u64> ran; };
  std::vector<Card> cards;
  double listed = -1000, last = 0;

  void list(double t) {
    if (t - listed < 120 && !cards.empty() || t - listed < 5) return;
    listed = t;
    if (!en || !ask || !stat || !shut) return;
    Info info[16];
    Enum e{16, info};
    if (en(&e)) return;
    std::vector<Card> now;
    for (ULONG i = 0; i < e.n; i++) {
      UINT kind = 0;
      Ask k{info[i].h, 15, &kind, sizeof kind};
      Reg reg{};
      Ask n{info[i].h, 8, &reg, sizeof reg};
      Stat s{};
      s.type = 0, s.luid = info[i].luid;
      bool ok = !ask(&k) && (kind & 1) && !(kind & 4) && !(kind & 64) && !stat(&s) && s.r.count[1];  // 能畫圖的真顯示卡
      if (!ok) { shut(&info[i].h); continue; }
      ask(&n);
      reg.name[259] = 0;
      Card c{info[i].h, info[i].luid, {}, std::min<ULONG>(s.r.count[1], 64), {}};
      c.now.name = reg.name, c.now.main = kind & 16;
      for (auto& o : cards) if (!memcmp(&o.luid, &c.luid, sizeof(LUID))) c.ran = o.ran;
      now.push_back(std::move(c));
    }
    for (auto& c : cards) shut(&c.h);
    cards = std::move(now);
    if (std::none_of(cards.begin(), cards.end(), [](auto& c) { return c.now.main; }) && !cards.empty()) cards[0].now.main = true;
    std::stable_sort(cards.begin(), cards.end(), [](auto& a, auto& b) { return a.now.main > b.now.main; });
  }
  void read(double t, bool temps, std::vector<GpuNow>& out) {
    list(t);
    double dt = t - last;
    last = t;
    for (auto& c : cards) {
      std::vector<u64> ran(c.nodes);
      double top = 0;
      for (ULONG i = 0; i < c.nodes; i++) {
        Stat s{};
        s.type = 5, s.luid = c.luid, s.id = i;
        if (stat(&s)) { listed = -1000; continue; }
        ran[i] = s.r.running;
        if (c.ran.size() == ran.size() && ran[i] >= c.ran[i] && dt > 0) top = std::max(top, double(ran[i] - c.ran[i]) / (dt * 1e7));
      }
      c.ran = std::move(ran);
      c.now.load = float(std::min(top * 100, 100.0));
      if (temps) {
        Perf p{};
        Ask a{c.h, 62, &p, sizeof p};
        c.now.temp = !ask(&a) && p.temp > 50 && p.temp < 1300 ? float(p.temp) / 10 : NAN;
      }
      out.push_back(c.now);
    }
  }
} gpus;

// ───────── 硬碟 ─────────
struct Disks {
  struct Disk { int no; HANDLE h; DISK_PERFORMANCE was{}; bool seen = false; DiskNow now; };
  std::vector<Disk> all;
  double listed = -1000;

  void list(double t) {
    if (t - listed < 60) return;
    listed = t;
    for (int i = 0; i < 8; i++) {
      bool have = std::any_of(all.begin(), all.end(), [&](auto& d) { return d.no == i; });
      if (have) continue;
      HANDLE h = CreateFileW(fmt(L"\\\\.\\PhysicalDrive%d", i).c_str(), 0, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
      if (h == INVALID_HANDLE_VALUE) continue;
      DISK_PERFORMANCE p{};
      DWORD n;
      if (!DeviceIoControl(h, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof p, &n, nullptr)) { CloseHandle(h); continue; }
      Disk d{i, h};
      d.now.no = i;
      all.push_back(d);
    }
  }
  static float temp(HANDLE h) {
    STORAGE_PROPERTY_QUERY q{};
    q.PropertyId = StorageDeviceTemperatureProperty, q.QueryType = PropertyStandardQuery;
    BYTE b[512] = {};
    DWORD n = 0;
    if (!DeviceIoControl(h, IOCTL_STORAGE_QUERY_PROPERTY, &q, sizeof q, b, sizeof b, &n, nullptr)) return NAN;
    auto* d = reinterpret_cast<STORAGE_TEMPERATURE_DATA_DESCRIPTOR*>(b);
    if (n < sizeof *d || !d->InfoCount) return NAN;
    int c = d->TemperatureInfo[0].Temperature;
    return c > 0 && c < 120 ? float(c) : NAN;
  }
  void read(double t, bool temps, std::vector<DiskNow>& out) {
    list(t);
    for (size_t i = 0; i < all.size();) {
      auto& d = all[i];
      DISK_PERFORMANCE p{};
      DWORD n;
      if (!DeviceIoControl(d.h, IOCTL_DISK_PERFORMANCE, nullptr, 0, &p, sizeof p, &n, nullptr)) {  // 拔掉了
        CloseHandle(d.h);
        all.erase(all.begin() + i);
        continue;
      }
      double span = double(p.QueryTime.QuadPart - d.was.QueryTime.QuadPart);
      if (d.seen && span > 0) {
        d.now.busy = float(std::clamp(100 * (1 - double(p.IdleTime.QuadPart - d.was.IdleTime.QuadPart) / span), 0.0, 100.0));
        d.now.rd = double(p.BytesRead.QuadPart - d.was.BytesRead.QuadPart) / (span / 1e7);
        d.now.wr = double(p.BytesWritten.QuadPart - d.was.BytesWritten.QuadPart) / (span / 1e7);
      }
      d.was = p, d.seen = true;
      if (temps) d.now.temp = temp(d.h);
      out.push_back(d.now);
      i++;
    }
  }
} disks;

// ───────── 執行緒 ─────────
std::mutex lock;
Now now;
Series line;
std::thread runner;
HANDLE wake = nullptr;
std::atomic<bool> quit{false}, wide_open{false}, dozing{false}, fresh{false}, asked{false};
str brief(const Now& n);

void loop(HWND to) {
  THREAD_POWER_THROTTLING_STATE eco{THREAD_POWER_THROTTLING_CURRENT_VERSION, THREAD_POWER_THROTTLING_EXECUTION_SPEED, THREAD_POWER_THROTTLING_EXECUTION_SPEED};
  SetThreadInformation(GetCurrentThread(), ThreadPowerThrottling, &eco, sizeof eco);  // 用省電的核心跑就夠了
  double was = seconds(), hot = -100;
  Now n;
  u64 up, down;
  net.read(was, up, down), cpu.load();
  bool begun = false;  // 第一次先讀快的，數字馬上就出來；顯示卡、硬碟下一輪再讀
  for (DWORD first = 300; !quit; first = 0) {
    WaitForSingleObject(wake, first ? first : dozing ? 10000 : DWORD(cf.every) * 1000);
    if (quit) break;
    if (double gap = seconds() - was; gap < .25) Sleep(DWORD((.25 - gap) * 1000));  // 隔太近算出來的速度會亂跳
    double t = seconds(), dt = t - was;
    was = t;
    bool tell = asked.exchange(false), all = wide_open || tell, slow = fresh.exchange(false) || t - hot >= 1.9;  // 溫度變得慢，兩秒讀一次就好
    if (slow) hot = t;
    auto want = [&](int i) { return all || cf.on[i] && (cf.strip || cf.floating); };

    net.read(t, up, down);
    dayAdd(up, down);
    n.up = double(up) / dt, n.down = double(down) / dt, n.day = dayToday();
    n.cpu = cpu.load();
    n.ghz = want(CPUF) ? cpu.ghz(t) : NAN;
    if (slow && (want(CPUT) || cf.aCpu)) n.cput = heat.read();

    MEMORYSTATUSEX m{sizeof m};
    GlobalMemoryStatusEx(&m);
    n.total = m.ullTotalPhys, n.used = m.ullTotalPhys - m.ullAvailPhys, n.mem = float(100.0 * double(n.used) / double(n.total));
    PERFORMANCE_INFORMATION pi{sizeof pi};
    if (GetPerformanceInfo(&pi, sizeof pi)) n.cache = u64(pi.SystemCache) * pi.PageSize, n.cused = u64(pi.CommitTotal) * pi.PageSize, n.climit = u64(pi.CommitLimit) * pi.PageSize;

    n.gpu.clear(), n.disk.clear();
    if (!begun) begun = fresh = true, SetEvent(wake);
    else if (!dozing) {
      gpus.read(t, slow && (want(GPUT) || cf.aGpu), n.gpu);
      disks.read(t, slow && want(DISKT), n.disk);
    }
    {
      std::lock_guard g(lock);
      now = n;
      if (!dozing) {
        float v[HISTS] = {float(n.down), float(n.up), n.cpu, n.mem, n.gload(), n.dbusy()};
        for (int h = 0; h < HISTS; h++) memmove(line.v[h], line.v[h] + 1, sizeof(float) * (HN - 1)), line.v[h][HN - 1] = v[h];
      }
    }
    if (tell) writeFile(dataDir() + L"\\report.txt", utf8(brief(n)));
    PostMessageW(to, WM_SAMPLE, 0, 0);
  }
}

}  // namespace

void senseAsk() { fresh = asked = true; if (wake) SetEvent(wake); }
float Now::gload() const { return gpu.empty() ? 0 : gpu[0].load; }
float Now::gtemp() const { return gpu.empty() ? NAN : gpu[0].temp; }
float Now::dbusy() const { float v = 0; for (auto& d : disk) v = std::max(v, d.busy); return v; }
float Now::dtemp() const { float v = NAN; for (auto& d : disk) if (!std::isnan(d.temp)) v = std::isnan(v) ? d.temp : std::max(v, d.temp); return v; }

void senseStart(HWND to) {
  wake = CreateEventW(nullptr, FALSE, FALSE, nullptr);
  net.only = cf.adapter;
  runner = std::thread(loop, to);
}
void senseStop() {
  quit = true;
  if (wake) SetEvent(wake);
  if (runner.joinable()) runner.join();
}
void senseWake() {
  { std::lock_guard g(net.m); net.only = cf.adapter; }
  net.again = true;
  if (wake) SetEvent(wake);
}
void senseLook(bool open, bool asleep) {
  bool more = open && !wide_open || !asleep && dozing;
  wide_open = open, dozing = asleep;
  if (more && wake) fresh = true, SetEvent(wake);
}
Now senseNow() { std::lock_guard g(lock); return now; }
Series senseSeries() { std::lock_guard g(lock); return line; }
void senseFake(const Now& n, const Series& s) { std::lock_guard g(lock); now = n, line = s; }

std::vector<std::pair<str, str>> adapters() {
  std::vector<std::pair<str, str>> out;
  PMIB_IF_TABLE2 tab = nullptr;
  if (GetIfTable2Ex(MIB_IF_TABLE_LEVEL(2), &tab)) return out;
  for (ULONG i = 0; i < tab->NumEntries; i++)
    if (Net::real(tab->Table[i])) out.push_back({Net::guid(tab->Table[i].InterfaceGuid), tab->Table[i].Description});
  FreeMibTable(tab);
  return out;
}

static str sources() {  // CPU 溫度從哪裡來
  str o = fmt(L"CPU 溫度來源：%ls\n", heat.from == 1 ? L"Intel" : heat.from == 2 ? L"Lenovo" : L"沒有");
  ULONG e = 0;
  double t = seconds();
  auto all = heat.rows(heat.esif, &e);
  if (!all.empty()) o += fmt(L"  Intel（%.1f 毫秒）\n", (seconds() - t) * 1000);
  for (auto& r : all) o += fmt(L"    %ls  %.1f°C（%lu）\n", r.name.c_str(), r.v.empty() ? 0 : Heat::celsius(r.v[0]), r.v.empty() ? 0 : r.v[0]);
  if (!heat.esif || e) o += fmt(L"  Intel  打不開（%lu）\n", e);
  t = seconds();
  float c = heat.lenovo();
  return o + fmt(L"  Lenovo  %ls  %.0f°C（%.1f 毫秒）\n", heat.leno ? heat.inst.c_str() : L"打不開", c, (seconds() - t) * 1000);
}
namespace {
str brief(const Now& n) {
  str o = fmt(L"%ls %ls，%ls權限\nCPU %.1f%%  %.2f GHz  %.1f°C\n記憶體 %.1f%%\n網路 ↓ %.0f  ↑ %.0f B/s\n", APP, VER, elevated() ? L"系統管理員" : L"一般", n.cpu, n.ghz, n.cput, n.mem, n.down, n.up) + sources();
  for (auto& x : n.gpu) o += fmt(L"顯示卡 %ls  %.0f%%  %.1f°C\n", x.name.c_str(), x.load, x.temp);
  for (auto& x : n.disk) o += fmt(L"硬碟 %d  %.0f%%  %.0f°C\n", x.no, x.busy, x.temp);
  PROCESS_MEMORY_COUNTERS_EX m{};
  FILETIME a, b, k, u;
  GetProcessMemoryInfo(GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*>(&m), sizeof m);
  GetProcessTimes(GetCurrentProcess(), &a, &b, &k, &u);
  return o + fmt(L"右下角的圖示：%ls\n自己用了 %.1f MB、CPU %.2f 秒，視窗 %lu、繪圖 %lu 個\n", trayOk() ? L"有" : L"沒有", double(m.PrivateUsage) / 1048576, double((u64(k.dwHighDateTime) + u.dwHighDateTime) * 4294967296.0 + k.dwLowDateTime + u.dwLowDateTime) / 1e7,
                 GetGuiResources(GetCurrentProcess(), GR_USEROBJECTS), GetGuiResources(GetCurrentProcess(), GR_GDIOBJECTS));
}
}  // namespace
str senseReport() {
  str o = fmt(L"%ls %ls，%ls權限\n", APP, VER, elevated() ? L"系統管理員" : L"一般");
  double t0 = seconds();
  u64 up, down;
  std::vector<GpuNow> g;
  std::vector<DiskNow> d;
  cpu.load(), cpu.ghz(t0), net.read(t0, up, down), gpus.read(t0, true, g), disks.read(t0, true, d);
  Sleep(1000);
  double t = seconds();
  g.clear(), d.clear();
  o += fmt(L"CPU %.1f%%  %.2f GHz\n", cpu.load(), cpu.ghz(t));
  float c = heat.read();
  o += fmt(L"CPU 溫度 %.1f\n", c) + sources();
  net.read(t, up, down);
  o += fmt(L"網路 ↓ %.0f  ↑ %.0f B/s，%zu 張網路卡\n", down / (t - t0), up / (t - t0), net.cards.size());
  for (auto& a : adapters()) o += L"  " + a.second + L"\n";
  gpus.read(t, true, g);
  for (auto& x : g) o += fmt(L"顯示卡 %ls  %.0f%%  %.1f°C%ls\n", x.name.c_str(), x.load, x.temp, x.main ? L"（主要）" : L"");
  disks.read(t, true, d);
  for (auto& x : d) o += fmt(L"硬碟 %d  %.0f%%  %.0f°C  讀 %.0f  寫 %.0f B/s\n", x.no, x.busy, x.temp, x.rd, x.wr);
  return o;
}
