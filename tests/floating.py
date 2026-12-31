# 浮動小視窗、自動清理；有全螢幕的遊戲時兩個都要讓開
from drive import *
conf = "nag = 0\nfloating = 1\nfx = 300\nfy = 300\nauto = 1\nauto_at = 50\n"
a = App(conf); time.sleep(1.2)
f = u.FindWindowW("sysbar.strip", None); a.ok("浮動小視窗在設定的位置", a.seen(f) and a.rect(f)[:2] == (300, 300), (a.seen(f), a.rect(f))); a.shot(f, "float")
mem = float(a.report().split("記憶體 ")[1].split("%")[0]); time.sleep(5.5)
if mem > 51: a.ok("用太多會自動清理", os.path.exists(a.d + "/clean.txt"), mem)
a.ok("結束", a.quit())
if os.path.exists(a.d + "/clean.txt"): os.remove(a.d + "/clean.txt")
a.start(busy=True); time.sleep(7.5)
f = u.FindWindowW("sysbar.strip", None); a.ok("全螢幕時浮動小視窗會躲起來", f and not a.seen(f)); a.ok("全螢幕時不會自動清理", not os.path.exists(a.d + "/clean.txt"))
a.done()
