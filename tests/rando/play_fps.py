"""Measures the frame rate for 30 seconds in Bob-omb Battlefield, with Mario running.

Usage: python tests/rando/play_fps.py <folder for pictures and saves> [width height]
Passes at 60 drawn frames (+-1) and 30 game steps (+-1) a second, with no wait over 34 ms.
"""
import os, re, shutil, sys, time
import drive, play_basics as P

save = os.path.join(os.path.abspath(sys.argv[1]), 'fps')
size = tuple(map(int, sys.argv[2:4])) if len(sys.argv) > 3 else (1920, 1080)
shutil.rmtree(save, ignore_errors=True)
g = drive.Game(save, size=size, args=['--fps-log'], pos=(40, 40))
try:
    g.start_slot()
    P.enter(g, P.BOB)
    P.press_until(g, lambda: any(g.objects('bhvStar')), 15, 'Bob-omb Battlefield to start')
    P.read_messages(g)
    P.pic(g, 'bob')
    before = os.path.getsize(os.path.join(save, 'out.txt'))
    end, keys = time.time() + 31, ('up', 'left', 'down', 'right')
    n = 0
    while time.time() < end:  # run in a square, jumping
        k = keys[n % 4]; n += 1
        g.key(k, True); g.press('a', after=0.8); g.key(k, False)
    w, h = g.shot_size()
finally: g.close()
text = open(os.path.join(save, 'out.txt')).read()[before:]
rows = [tuple(map(float, r)) for r in re.findall(r'drawn ([\d.]+) steps ([\d.]+) longest ([\d.]+)', text)][1:]
drawn, steps = (sum(r[i] for r in rows) / len(rows) for i in (0, 1))
worst = max(r[2] for r in rows)
low = min(r[0] for r in rows)
ok = len(rows) >= 28 and abs(drawn - 60) <= 1 and abs(steps - 30) <= 1 and worst <= 34
print(f"{'PASS' if ok else 'FAIL'}: {w}x{h}, {len(rows)} s: drawn {drawn:.1f} (lowest second {low:.1f}), game steps {steps:.1f}, longest wait {worst:.1f} ms")
sys.exit(not ok)
