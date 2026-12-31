# 面板的清理、流量紀錄、「顯示」頁的每一種元件
from drive import *
a = App("nag = 0\n"); time.sleep(.6)
p = a.panel(); time.sleep(1); a.shot(p, "panel")
a.click(p, 310, 204, .05); a.shot(p, "clean1"); time.sleep(1.5); a.shot(p, "clean2"); a.ok("清理按鈕", os.path.exists(a.d + "/clean.txt")); a.key(p, 0x1B)
w = a.pref(0); a.ok("流量紀錄開對頁", w); a.shot(w, "traffic"); X = a.right
a.click(w, 200, 76); a.click(w, X - 40, 76); a.hover(w, 500, 300); a.shot(w, "year")
a.click(w, 60, 30, .3)
a.click(w, X - 34, 125); c = a.cfg(); a.ok("關掉工作列", c["strip"] == "0", c["strip"]); a.click(w, X - 34, 125)
a.click(w, X - 130, 181); c = a.cfg(); a.ok("一排", c["rows"] == "1" and c["strip"] == "1", (c["rows"], c["strip"])); a.click(w, X - 50, 181)
a.click(w, X - 28, 281); a.click(w, X - 28, 281); c = a.cfg(); a.ok("往中間移兩格", c["shift"] == "8", c["shift"])
a.hold(w, X - 28, 331, .75); c = a.cfg(); a.ok("按著不放會一直加", int(c["font"]) >= 12, c["font"])
a.click(w, X - 34, 381); a.click(w, X - 46, 437); a.click(w, X - 50, 493); a.click(w, X - 130, 549); c = a.cfg()
v = [c[k] for k in ("bold", "color", "label", "bits")]; a.ok("粗體、彩色、不顯示名稱、MB/s", v == ["1", "3", "1", "0"], v); a.shot(w, "show1")
a.wheel(w, 6); a.shot(w, "show2")
a.key(w, 0x1B); a.ok("Esc 關設定", a.gone("sysbar.pref"))
a.done()
