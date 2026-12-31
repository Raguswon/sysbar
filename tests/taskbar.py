# 做一條假的工作列：位置、讓開別的小工具、檔案總管重開；再開關很多次，看會不會越吃越多
from drive import *
import re, threading
WNDPROC = C.WINFUNCTYPE(C.c_ssize_t, W.HWND, W.UINT, W.WPARAM, W.LPARAM)
u.DefWindowProcW.restype = C.c_ssize_t; u.DefWindowProcW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
u.CreateWindowExW.restype = W.HWND; u.CreateWindowExW.argtypes = [W.DWORD, W.LPCWSTR, W.LPCWSTR, W.DWORD] + [C.c_int] * 4 + [W.HWND, W.HMENU, W.HINSTANCE, W.LPVOID]
class WC(C.Structure): _fields_ = [("style", W.UINT), ("proc", WNDPROC), ("a", C.c_int), ("b", C.c_int), ("inst", W.HINSTANCE), ("icon", W.HANDLE), ("cur", W.HANDLE), ("bg", W.HANDLE), ("menu", W.LPCWSTR), ("name", W.LPCWSTR)]
proc = WNDPROC(lambda h, m, a, b: u.DefWindowProcW(h, m, a, b)); bar, jobs, ready = {}, [], threading.Event()
def make():
    bar["b"] = u.CreateWindowExW(0x8000088, "Shell_TrayWnd", None, 0x90000000, 0, 1020, 1920, 60, None, None, None, None)
    bar["t"] = u.CreateWindowExW(0, "TrayNotifyWnd", None, 0x50000000, 1406, 0, 514, 60, bar["b"], None, None, None)
def pump():
    desktop("sysbar-taskbar")
    for n in ("Shell_TrayWnd", "TrayNotifyWnd"): u.RegisterClassW(C.byref(WC(0, proc, 0, 0, None, None, None, None, None, n)))
    make(); ready.set(); m = W.MSG()
    while True:
        while u.PeekMessageW(C.byref(m), None, 0, 0, 1): u.TranslateMessage(C.byref(m)); u.DispatchMessageW(C.byref(m))
        while jobs: j, e = jobs.pop(0); j(); e.set()
        time.sleep(.004)
def do(j): e = threading.Event(); jobs.append((j, e)); e.wait(5)
def again(): u.DestroyWindow(W.HWND(bar["b"])); make()
threading.Thread(target=pump, daemon=True).start(); ready.wait(5)
a = App("nag = 0\nitems = net,cputemp,mem,cpu\n")
def strip(t=3.0):
    e = time.time() + t
    while time.time() < e:
        h = u.FindWindowExW(W.HWND(bar["b"]), None, "sysbar.strip", None)
        if a.seen(h): return h
        time.sleep(.05)
h = strip(); time.sleep(.5); r = a.rect(h); a.ok("放在右邊", 1390 <= r[2] <= 1406 and r[1] >= 1020 and r[3] <= 1080, r)
do(lambda: u.MoveWindow(W.HWND(bar["t"]), 1300, 0, 620, 60, True)); time.sleep(1.4); r = a.rect(h); a.ok("右下角圖示變多會跟著讓", 1284 <= r[2] <= 1300, r)
a.click(h, 40, 20, .1, False); p = a.find("sysbar.panel"); time.sleep(.3); q = a.rect(p); a.ok("點一下開面板，在工作列上面", 960 < q[3] <= 1020, q)
a.click(h, 40, 20, .1, False); a.ok("再點一下關掉", a.gone("sysbar.panel"))
do(again); u.PostMessageW(a.main, u.RegisterWindowMessageW("TaskbarCreated"), 0, 0); a.ok("檔案總管重開後會回來", strip() and a.alive())
do(again); time.sleep(1.3); a.ok("沒收到通知也會自己回來", strip())
def use(): return [float(x) for x in re.search(r"用了 ([\d.]+) MB、CPU ([\d.]+) 秒，視窗 (\d+)、繪圖 (\d+)", a.report()).groups()]
def rounds(n):
    for i in range(n): p = a.panel(1); time.sleep(.03); a.key(p, 0x1B, .02); a.gone("sysbar.panel", 1)
rounds(40); one = use(); rounds(120); two = use(); print("   記憶體 MB、CPU 秒、視窗、繪圖：", one, "→", two)
a.ok("開關很多次不會越吃越多", two[2] <= one[2] + 2 and two[3] <= one[3] + 2 and two[0] < one[0] + 3, (one, two))
a.done()
