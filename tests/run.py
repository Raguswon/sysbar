"""全部一起跑：python tests/run.py（要先編好 sysbar.exe；圖片和設定留在 %TEMP%/sysbar-test）"""
import os, subprocess, sys, time
here = os.path.dirname(os.path.abspath(__file__)); env = dict(os.environ, PYTHONUTF8="1"); t = time.time()
names = sys.argv[1:] or ["first", "show", "pages", "names", "floating", "taskbar"]
jobs = [(n, subprocess.Popen([sys.executable, os.path.join(here, n + ".py")], stdout=subprocess.PIPE, stderr=subprocess.STDOUT, env=env, encoding="utf-8")) for n in names]
bad = 0
for n, p in jobs:
    try: o = p.communicate(timeout=90)[0]
    except subprocess.TimeoutExpired: p.kill(); o = p.communicate()[0] + "BAD 太久沒結束\n"
    bad += p.returncode != 0
    print(f"── {n}：{'通過' if not p.returncode else '有問題'}\n{o}", end="")
print(f"\n{len(jobs) - bad}/{len(jobs)} 通過，{time.time() - t:.0f} 秒"); sys.exit(bool(bad))
