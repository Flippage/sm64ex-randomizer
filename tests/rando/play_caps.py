"""What the caps do to a character: shine under the metal cap, see-through under the vanish cap, wings for the wing cap.

Usage: python tests/rando/play_caps.py <folder for saves>
"""
import concurrent.futures as F, os, struct, sys, time, zlib

import drive

OUT = sys.argv[1]
WING, METAL, VANISH = 8, 4, 2


def fn(n): return struct.pack('<Ii', 0x434E5546, n)
def to(name): return struct.pack('<IB', 0x52544E50, len(name)) + name.encode() + bytes(4)
def word(v): return v if isinstance(v, bytes) else struct.pack('<I', v & 0xFFFFFFFF)
def item(kind, name, count, data): return struct.pack('<BB', kind, len(name)) + name.encode() + struct.pack('<I', count) + data
def lst(name, *pairs): return item(4, name, len(pairs), b''.join(word(v) for p in pairs for v in p))


def character(own_look=False):
    """A pink board, from below the ground to above Mario's head, that counts as his head."""
    corners = b''.join(struct.pack('<6h4B', x, y, z, 0, 0, 0, 255, 0, 255, 255) for x, y, z in ((-60, 0, -60), (180, 0, -60), (180, 0, 60), (-60, 0, 60)))
    stop = 0xDF000000, 0
    board = lst('board', (0, 0x424F4F02), (0xD9FDF9FF, 0), (0xFCFFFFFF, 0xFFFE793C), (0x01004008, to('v')), (0x05000204, 0), (0x05000406, 0), (0xD9FFFFFF, 0x020400), stop)
    show = 0x15 | 1 << 8, to('board')
    if own_look: show = 0x0E, fn(7), 0x04, *show, *show, *show, *show, 0x05  # as packs made for other versions of the game have
    # it stands up: x is up in the head, as it is in Mario's
    words = [0x0B, 0x04, 0x10, 0, 0, 0x4000 << 16, 0x04, 0x18, fn(4), 0x12, 0, 0x04, 0x15 | 1 << 8, to('keep'), *show, 0x05, 0x05, 0x05, 0x01]
    raw = item(3, 'v', 4, corners) + lst('keep', (0, 0x424F4E02), stop) + board + item(5, 'geo', len(words), b''.join(map(word, words)))
    return b'DYNOSBIN' + struct.pack('<Q', len(raw)) + zlib.compress(raw)


def look(g, caps):
    """How many points are pink, somewhat pink, and grey."""
    g.set_mario('flags', 'I', 0x10 | (caps or 1))
    g.set_mario('capTimer', 'H', 600 if caps else 0)
    time.sleep(0.6)
    g.w('gShotWanted', 'B', 1)
    g.wait(lambda: not g.r('gShotWanted', 'B'), 3, 'a picture')
    w, h = g.r('gShotSize', '2i')
    px = g.raw(g.r('gShot', 'Q'), w * h * 3)
    pink = some = grey = 0
    for i in range(0, len(px), 3):
        r, gr, b = px[i], px[i + 1], px[i + 2]
        if r > 240 and gr < 15 and b > 240: pink += 1
        elif min(r, b) > gr + 40: some += 1
        elif max(r, gr, b) - min(r, gr, b) < 12 and gr > 60: grey += 1
    return pink, some, grey


def play(own_look):
    save = os.path.join(OUT, f'{own_look}_{time.time_ns()}')
    os.makedirs(save)
    path = os.path.join(save, 'board_geo.bin')
    with open(path, 'wb') as f: f.write(character(own_look))
    wrong, g = [], None
    def expect(right, what):
        if not right: wrong.append(what)
    try:
        g = drive.Game(save, size=(640, 480), args=['--slot', '1', '--new', 'SMR2-12345-74606-3', '--character', path])
        g.start_slot(); time.sleep(4)  # the camera has to come to rest
        plain = look(g, 0)
        g.shot(os.path.join(save, 'plain.png'))
        expect(plain[0] > 1500, f'the board can hardly be seen: {plain}')
        for name, caps in dict(metal=METAL, vanish=VANISH, wing=WING, all=WING | METAL | VANISH).items():
            now = look(g, caps)
            g.shot(os.path.join(save, name + '.png'))
            if own_look: expect(now[0] > plain[0] * 0.9, f'{name}: changed a character that has looks of its own: {plain} {now}')
            elif caps & VANISH: expect(now[0] < plain[0] * 0.1, f'{name}: not see-through: {plain} {now}')
            elif caps & METAL: expect(now[0] < plain[0] * 0.1, f'{name}: not metal: {plain} {now}')
            else: expect(now[0] > plain[0] * 0.8 and now[2] > plain[2] + 150, f'{name}: no wings: {plain} {now}')
            if caps == VANISH and not own_look: expect(now[1] > plain[0] * 0.1, f'{name}: nothing left to see: {plain} {now}')
            after = look(g, 0)
            expect(abs(after[0] - plain[0]) < plain[0] * 0.1 and abs(after[2] - plain[2]) < 100, f'{name}: something is left of it: {plain} {after}')
    except Exception as e: wrong.append(repr(e)[:300])
    finally:
        if g: g.close()
    return [('own looks, ' if own_look else '') + w for w in wrong]


with F.ThreadPoolExecutor(2) as pool: wrong = sum(pool.map(play, (False, True)), [])
print(*wrong, sep='\n')
print(f'{"FAIL" if wrong else "PASS"} caps: {len(wrong)} wrong')
sys.exit(bool(wrong))
