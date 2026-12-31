# 改名稱（真的打中文進去）、換順序
from drive import *
a = App("nag = 0\n"); time.sleep(.5); w = a.pref(); X = a.right; a.wheel(w, 9)
box = lambda: u.FindWindowExW(W.HWND(w), None, "EDIT", None)
hit = None
for y in range(20, 120, 8):
    a.click(w, X - 14 - 184 + 50, y, .12)
    if box(): hit = y; break
e = box(); a.ok("點名稱會變成輸入框", e, hit)
if e:
    for ch in "網速下": u.PostMessageW(e, 0x102, ord(ch), 0)
    time.sleep(.1); a.shot(w, "edit"); u.PostMessageW(e, 0x100, 0x0D, 0); time.sleep(.2); c = a.cfg()
    a.ok("打的中文存進去", "網速下" in c.values(), {k: v for k, v in c.items() if k.startswith("label_")}); a.ok("輸入框收掉了", not box())
    was = c["items"]; a.click(w, X - 29, hit, .2); now = a.cfg()["items"]; a.ok("往下換順序", was != now and sorted(was.split(",")) == sorted(now.split(",")), (was, now))
a.shot(w, "after"); a.done()
