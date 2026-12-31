"""在看不到的桌面上開 sysbar，送滑鼠鍵盤訊息，把視窗內容存成圖。不會出現在你的畫面上。

程式一定從暫存資料夾執行：sysbar 在那裡會拒絕設定自動啟動，所以測試不會跳權限視窗，也不會改到開機設定。"""
import ctypes as C, os, shutil, struct, sys, tempfile, time, zlib
from ctypes import wintypes as W
u, k, g = C.WinDLL("user32", use_last_error=True), C.WinDLL("kernel32", use_last_error=True), C.WinDLL("gdi32")
C.WinDLL("shcore").SetProcessDpiAwareness(2)
u.CreateDesktopW.restype = W.HANDLE; u.FindWindowW.restype = W.HWND; u.FindWindowExW.restype = W.HWND
u.GetDC.restype = W.HDC; g.CreateCompatibleDC.restype = W.HDC; g.CreateCompatibleBitmap.restype = W.HBITMAP; g.SelectObject.restype = W.HGDIOBJ
u.SetThreadDesktop.argtypes = [W.HANDLE]; u.PostMessageW.argtypes = u.SendMessageW.argtypes = [W.HWND, W.UINT, W.WPARAM, W.LPARAM]
HERE = os.path.dirname(os.path.abspath(__file__))
EXE = os.environ.get("SYSBAR_EXE") or os.path.join(HERE, "..", "sysbar.exe")
class SI(C.Structure):
    _fields_ = [("cb", W.DWORD), ("r", W.LPWSTR), ("desk", W.LPWSTR), ("title", W.LPWSTR)] + [(n, W.DWORD) for n in "x y xs ys xc yc fill flags".split()] + [("show", W.WORD), ("r2", W.WORD), ("lp", C.c_void_p), ("i", W.HANDLE), ("o", W.HANDLE), ("e", W.HANDLE)]
class PI(C.Structure):
    _fields_ = [("hp", W.HANDLE), ("ht", W.HANDLE), ("pid", W.DWORD), ("tid", W.DWORD)]

def desktop(name):
    d = u.CreateDesktopW(name, None, None, 0, 0x10000000, None)
    assert d and u.SetThreadDesktop(d), C.get_last_error()
    return d

class App:
    def __init__(self, conf=None, busy=False):
        self.name = os.path.splitext(os.path.basename(sys.argv[0]))[0]
        self.dir = os.environ.get("SYSBAR_OUT") or os.path.join(tempfile.gettempdir(), "sysbar-test")
        self.d = os.path.join(self.dir, self.name)
        shutil.rmtree(self.d, ignore_errors=True); os.makedirs(self.d)
        self.exe = os.path.join(self.d, "sysbar.exe"); shutil.copy(EXE, self.exe)
        assert "\\temp\\" in self.exe.lower(), "只能在暫存資料夾裡測"
        if conf is not None: open(self.d + "/config.ini", "w", encoding="utf-8").write(conf)
        self.desk, self.bad = desktop("sysbar-" + self.name), []
        self.start(busy)
    def start(self, busy=False):
        os.environ["SYSBAR_DATA"] = self.d
        os.environ.pop("SYSBAR_BUSY", None)
        if busy: os.environ["SYSBAR_BUSY"] = "1"
        s, self.p = SI(), PI(); s.cb = C.sizeof(s); s.desk = "sysbar-" + self.name
        assert k.CreateProcessW(self.exe, C.create_unicode_buffer(f'"{self.exe}"'), None, None, False, 0, None, None, C.byref(s), C.byref(self.p)), C.get_last_error()
        self.main = self.find("sysbar.main")
        assert self.main, "沒開起來"
    # 找視窗
    def find(self, cls, t=4.0):
        e = time.time() + t
        while time.time() < e:
            h = u.FindWindowW(cls, None)
            if h: return h
            time.sleep(.03)
    def gone(self, cls, t=2.0):
        e = time.time() + t
        while time.time() < e:
            if not u.FindWindowW(cls, None): return True
            time.sleep(.03)
        return False
    def dpi(self, h): return u.GetDpiForWindow(W.HWND(h)) / 96
    def size(self, h): r = W.RECT(); u.GetClientRect(W.HWND(h), C.byref(r)); s = self.dpi(h); return r.right / s, r.bottom / s
    def rect(self, h): r = W.RECT(); u.GetWindowRect(W.HWND(h), C.byref(r)); return r.left, r.top, r.right, r.bottom
    def seen(self, h): return bool(h and u.IsWindowVisible(W.HWND(h)))
    # 滑鼠鍵盤：座標用畫面上的單位
    def at(self, h, x, y): s = self.dpi(h); return int(y * s) << 16 | int(x * s) & 0xFFFF
    def click(self, h, x, y, wait=.12, move=True):  # move=False：真的滑鼠不在那裡，送移動訊息會馬上收到「離開」
        for m, a in ((0x200, 0), (0x201, 1), (0x202, 0))[not move:]: u.PostMessageW(h, m, a, self.at(h, x, y))
        time.sleep(wait)
    def hold(self, h, x, y, t):
        l = self.at(h, x, y); u.PostMessageW(h, 0x200, 0, l); u.PostMessageW(h, 0x201, 1, l); time.sleep(t)
        for _ in range(3): u.PostMessageW(h, 0x200, 1, l)
        u.PostMessageW(h, 0x202, 0, l)
    def hover(self, h, x, y): u.PostMessageW(h, 0x200, 0, self.at(h, x, y)); time.sleep(.1)
    def wheel(self, h, n):
        for _ in range(abs(n)): u.PostMessageW(h, 0x20A, ((-120 if n > 0 else 120) & 0xFFFF) << 16, 0)
        time.sleep(.15)
    def key(self, h, vk, wait=.1): u.PostMessageW(h, 0x100, vk, 0); time.sleep(wait)
    def tell(self, name): u.PostMessageW(self.main, u.RegisterWindowMessageW(name), 0, 0)
    # 常用的步驟
    def panel(self, t=4.0): self.tell("sysbar.show"); return self.find("sysbar.panel", t)
    def pref(self, button=1):  # 面板最下面一排：0 流量紀錄 1 設定
        p = self.panel(); time.sleep(.3); _, h = self.size(p); self.click(p, (60, 190)[button], h - 30); w = self.find("sysbar.pref"); time.sleep(.3)
        self.right = 172 + 12 + min(self.size(w)[0] - 172 - 36, 700)  # 內容的右緣
        return w
    def cfg(self):
        time.sleep(.65)  # 改完半秒才存檔
        return dict(l.split(" = ", 1) if " = " in l else (l.strip(" ="), "") for l in open(self.d + "/config.ini", encoding="utf-8").read().splitlines())
    def report(self):
        f = self.d + "/report.txt"
        if os.path.exists(f): os.remove(f)
        self.tell("sysbar.report")
        for _ in range(50):
            time.sleep(.1)
            if os.path.exists(f):
                t = open(f, encoding="utf-8").read()
                if "繪圖" in t: return t
    def shot(self, h, name):
        r = W.RECT(); u.GetClientRect(W.HWND(h), C.byref(r)); w, hh = r.right, r.bottom
        d = u.GetDC(None); m = g.CreateCompatibleDC(W.HDC(d)); b = g.CreateCompatibleBitmap(W.HDC(d), w, hh); o = g.SelectObject(W.HDC(m), W.HGDIOBJ(b))
        u.PrintWindow(W.HWND(h), W.HDC(m), 3)
        bi = struct.pack("<IiiHHIIiiII", 40, w, -hh, 1, 32, 0, 0, 0, 0, 0, 0); buf = C.create_string_buffer(w * hh * 4)
        g.GetDIBits(W.HDC(m), W.HBITMAP(b), 0, hh, buf, bi, 0)
        g.SelectObject(W.HDC(m), W.HGDIOBJ(o)); g.DeleteObject(W.HGDIOBJ(b)); g.DeleteDC(W.HDC(m)); u.ReleaseDC(None, W.HDC(d))
        a = bytearray(buf.raw); a[0::4], a[2::4] = a[2::4], a[0::4]; a[3::4] = b"\xff" * (w * hh)
        raw = b"".join(b"\0" + bytes(a[i * w * 4:(i + 1) * w * 4]) for i in range(hh))
        part = lambda t, x: struct.pack(">I", len(x)) + t + x + struct.pack(">I", zlib.crc32(t + x))
        open(f"{self.d}/{name}.png", "wb").write(b"\x89PNG\r\n\x1a\n" + part(b"IHDR", struct.pack(">2I5B", w, hh, 8, 6, 0, 0, 0)) + part(b"IDAT", zlib.compress(raw, 6)) + part(b"IEND", b""))
    # 結果
    def ok(self, what, good, got=""):
        print("OK " if good else "BAD", what, "" if good else repr(got), flush=True)
        if not good: self.bad.append(what)
    def alive(self): return k.WaitForSingleObject(self.p.hp, 0) == 0x102
    def quit(self):
        self.tell("sysbar.quit"); r = k.WaitForSingleObject(self.p.hp, 5000)
        c = W.DWORD(); k.GetExitCodeProcess(self.p.hp, C.byref(c))
        if r: k.TerminateProcess(self.p.hp, 9)
        return r == 0 and c.value == 0
    def done(self):
        self.ok("正常結束，沒有當掉", self.quit() and not os.path.exists(self.d + "/crash.txt"))
        sys.exit(bool(self.bad))
