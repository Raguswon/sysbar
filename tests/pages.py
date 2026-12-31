# 其他頁：自動清理、快速鍵、提醒、網路卡、鍵盤
from drive import *
a = App("nag = 0\nauto_at = 85\n"); time.sleep(.5); w = a.pref(); X = a.right
a.click(w, 60, 70, .3); a.shot(w, "clean"); a.wheel(w, 20); H = a.size(w)[1]; b, row = H - 16, {}
for n, h in (("tell", 46), ("middle", 58), ("hot", 58), ("_", 40), ("polite", 58), ("timer", 46), ("auto", 58)): row[n] = b - 4 - h / 2; b -= h + 4  # 從頁尾往上數
for n in ("tell", "middle", "polite", "timer", "auto"): a.click(w, X - 34, row[n])
c = a.cfg(); v = [c[k] for k in ("tell", "middle", "polite", "timer", "auto")]; a.ok("通知、中鍵、全螢幕、定時、自動", v == ["1", "0", "0", "1", "1"], v)
a.click(w, X - 14 - 60 - 13, row["auto"]); c = a.cfg(); a.ok("改成超過 86%", c["auto_at"] == "86", c["auto_at"]); a.shot(w, "clean_set")
a.click(w, X - 60, row["hot"]); a.key(w, 0x41); c = a.cfg(); a.ok("快速鍵只按 A 不收", c["hotkey"] == "0", c["hotkey"]); a.key(w, 0x7E); c = a.cfg(); a.ok("按 F15 收下", c["hotkey"] == str(0x7E), c["hotkey"])
a.click(w, X - 60, row["hot"]); a.key(w, 0x2E); c = a.cfg(); a.ok("Delete 取消", c["hotkey"] == "0", c["hotkey"])
a.click(w, 60, 110, .3)
for y in (23, 79, 137, 187): a.click(w, X - 34, 40 + 12 + 8 + 28 + y, .15)
c = a.cfg(); v = [c[k] for k in ("a_mem", "a_cpu", "a_gpu", "a_day")]; a.ok("四個提醒都能打開", v == ["1"] * 4, v); a.shot(w, "warn")
a.click(w, 60, 190, .3); a.click(w, 400, 430, .2); c = a.cfg(); a.ok("選網路卡", c["adapter"].startswith("{"), c["adapter"]); a.shot(w, "more")
a.click(w, 400, 370, .2); c = a.cfg(); a.ok("改回自動", c["adapter"] == "", c["adapter"])
a.click(w, 60, 30, .3); a.wheel(w, 9); a.shot(w, "items"); a.key(w, 0x24); a.key(w, 0x09); a.key(w, 0x09); a.shot(w, "focus")
a.done()
