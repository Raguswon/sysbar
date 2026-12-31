# 第一次開、自動啟動的卡片、帶入舊程式的設定、已經開著又點一次
from drive import *
import winreg
a = App()
p = a.find("sysbar.panel"); a.ok("第一次開會自己打開面板", p); time.sleep(.7); a.shot(p, "first")
old = [os.environ[d] + r"\TrafficMonitor\history_traffic.dat" for d in ("APPDATA", "ProgramFiles(x86)", "ProgramFiles") if d in os.environ]
days = {l.split()[0] for f in old if os.path.exists(f) for l in open(f, encoding="utf-8", errors="replace") if l.count("/") == 3}
if days:
    n = len(open(a.d + "/traffic.csv", encoding="utf-8").readlines()) - 1
    a.ok(f"帶入 TrafficMonitor 的流量紀錄（{len(days)} 天）", abs(n - len(days)) <= 1, (n, len(days)))
W0, H = a.size(p); y = H - 14 - 32 - 8 - 25
a.click(p, 60, y, .5); a.shot(p, "refused"); a.ok("在暫存資料夾不能設定自動啟動", a.cfg()["logon"] == "0")
a.click(p, 170, y, .8); a.ok("按「不用了」就不再出現", a.cfg()["nag"] == "0" and a.size(p)[1] < H - 100, a.size(p)); a.shot(p, "nag")
a.key(p, 0x1B); a.ok("Esc 關面板", a.gone("sysbar.panel"))
was = a.p; s, q = SI(), PI(); s.cb = C.sizeof(s); s.desk = "sysbar-" + a.name
k.CreateProcessW(a.exe, None, None, None, False, 0, None, None, C.byref(s), C.byref(q)); r = k.WaitForSingleObject(q.hp, 5000)
a.ok("再點一次程式：只會叫出面板，不會開兩份", r == 0 and a.find("sysbar.panel") and a.alive(), r)
k.CreateProcessW(a.exe, C.create_unicode_buffer(f'"{a.exe}" --typo'), None, None, False, 0, None, None, C.byref(s), C.byref(q)); r = k.WaitForSingleObject(q.hp, 5000); c = W.DWORD(); k.GetExitCodeProcess(q.hp, C.byref(c))
a.ok("打錯的參數不會開起來", r == 0 and c.value == 2, (r, c.value))
try: v = winreg.QueryValueEx(winreg.OpenKey(winreg.HKEY_CURRENT_USER, r"Software\Microsoft\Windows\CurrentVersion\Run"), "sysbar")[0]
except OSError: v = ""
a.ok("沒有動到開機設定", "\\temp\\" not in v.lower(), v)
a.done()
