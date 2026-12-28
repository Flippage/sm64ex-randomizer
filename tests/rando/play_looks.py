"""Checks random colors, music and skies in the real game, that they can be turned off,
and that they never move anything.

Usage: python tests/rando/play_looks.py <folder for pictures and saves>
"""
import os, sys, time
import drive, play_basics as P
from play_run import folder

P.OUT = OUT = os.path.abspath(sys.argv[1])
CODE = 'SMR1-12345-74606-3'
BOB, CASTLE = 9, 6
YELLOW, RED, BLUE = 'coin_seg3_vertex_030056C0', 'coin_seg3_vertex_03005740', 'coin_seg3_vertex_03005700'
STARS = ('bhvStar', 'bhvStarNoRandom')


def look(name, n, looks):
    """What Bob-omb Battlefield looks and sounds like, and where its things are."""
    g = drive.Game(folder(name), size=(960, 540), args=['--slot', '1', '--new', CODE, '--looks', looks],
                   pos=(20 + 240 * n, 20 + 100 * n))
    try:
        g.start_slot()
        time.sleep(1)
        P.pic(g, 'start')
        P.enter_act(g, BOB, 1, 2)
        time.sleep(1)
        P.pic(g, 'bob')
        area = g.r('gCurrentArea', 'Q')
        out = dict(cap=g.r('mario_red_lights_group', '3B', 8), skin=g.r('mario_beige_lights_group', '3B', 8),
                   coins=[g.r(v, '3B', g.i['Vtx.cn']) for v in (YELLOW, RED, BLUE)],
                   song=g.r(area, 'H', g.i['Area.musicParam2']), playing=g.r('sBackgroundMusicQueueSize', 'B'),
                   stars={g.obj(s, 'oBehParams', 'I') >> 24: g.obj(s, 'starColor', 'I')
                          for b in STARS if 'sym.' + b in g.i for s in g.objects(b)})
        size = g.i['Object.size']
        out['places'] = sorted((g.obj(a, 'randoId', 'I'), *g.obj(a, 'oPosX', '3f'))
                               for b in ('bhvStar', 'bhvYellowCoin', 'bhvRedCoin', 'bhvOneUp', 'bhvExclamationBox')
                               if 'sym.' + b in g.i for a in g.objects(b) if g.obj(a, 'randoId', 'I'))
        star = next((s for b in STARS if 'sym.' + b in g.i for s in g.objects(b)), None)
        if star:
            x, y, z = g.obj(star, 'oPosX', '3f')
            g.place(x + 350, y + 50, z + 350, -0x6000)
            time.sleep(1.2)
            P.pic(g, 'star')
        return out
    finally: g.close()


def random_looks(): return look('on', 0, '1,1,1,1,1')
def original_looks(): return look('off', 1, '0,0,0,0,0')
def skin_and_silence(): return look('skin', 2, '2,2,1,1,3')


if __name__ == '__main__':
    import concurrent.futures as F
    with F.ThreadPoolExecutor(3) as ex:
        on, off, skin = [j.result() for j in [ex.submit(f) for f in (random_looks, original_looks, skin_and_silence)]]
    bad = 0
    for what, ok in (
        ('original colors when off', off['cap'] == (255, 0, 0) and off['coins'] == [(255, 255, 0), (255, 0, 0), (120, 120, 255)]
         and set(off['stars'].values()) <= {0}),
        ('random colors when on', on['cap'] != off['cap'] and all(a != b for a, b in zip(on['coins'], off['coins']))),
        ('skin only changes when asked', on['skin'] == off['skin'] != skin['skin']),
        ('stars have colors of their own', len(set(on['stars'].values())) == len(on['stars']) > 0 and 0 not in on['stars'].values()),
        ('one color for all stars', len(set(skin['stars'].values())) == 1),
        ('music on, original and off', on['song'] != off['song'] == 3 and off['playing'] and on['playing'] and not skin['playing']),
        ('looks move nothing', len(on['places']) > 10 and on['places'] == off['places'] == skin['places']),
    ):
        print('PASS' if ok else 'FAIL', what); bad += not ok
    if bad:
        for name, r in (('on', on), ('off', off), ('skin', skin)):
            print(name, {k: v for k, v in r.items() if k != 'places'}, len(r['places']))
    sys.exit(bad > 0)
