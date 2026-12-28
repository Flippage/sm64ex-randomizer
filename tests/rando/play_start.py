"""Checks that Start on the title screen goes straight to controlling Mario, in the chosen save file.

Usage: python tests/rando/play_start.py <folder for pictures and saves>
Uses the game's default settings, as a player's first start would.
"""
import concurrent.futures as F, os, shutil, struct, subprocess, sys, time
import drive, play_basics as P

OUT = os.path.abspath(sys.argv[1])


def start(name, n, args, fresh=True):
    save = os.path.join(OUT, name)
    if fresh: shutil.rmtree(save, ignore_errors=True)
    g = drive.Game(save, size=(960, 540), args=args, pos=(20 + 300 * n, 20 + 150 * n))
    try:
        g.start_slot()
        P.pic(g, 'started')
        before = g.mario('pos', '3f')
        g.press('up', hold=0.7)
        after = g.mario('pos', '3f')
        P.expect(abs(after[0] - before[0]) + abs(after[2] - before[2]) > 100, "Mario didn't move with the stick")
    except Exception: g.close(); raise
    return g


def slots_used(save):
    data = open(os.path.join(save, 'sm64_save_file.bin'), 'rb').read()
    return [n + 1 for n in range(4) if struct.unpack_from('<I', data, n * 112 + 8)[0]]


def no_choice():
    g = start('default', 0, [])
    try: P.expect(g.r('gCurrSaveFileNum', 'h') == 1, 'not file 1')
    finally: g.close()
    return 'one press of Start gives control of Mario, in file 1'


def file_three():
    g = start('three', 1, ['--slot', '3'])
    try:
        P.enter(g, P.BOB)
        P.press_until(g, lambda: any(g.objects('bhvStar')), 15, 'Bob-omb Battlefield to start')
        P.read_messages(g)
        x, y, z = g.obj(next(g.objects('bhvStar')), 'oPosX', '3f')
        g.place(x, y - 60, z)
        g.wait(lambda: g.saved(2)[1][0], 8, 'the star to count')
        P.press_until(g, lambda: g.level() == P.CASTLE, 25, 'the castle after the star')
        time.sleep(3)
        P.press_until(g, lambda: g.mario('action', 'I') == 0x0C400201, 15, 'saving')
    finally: g.close()
    P.expect(slots_used(g.save) == [3], f'files used: {slots_used(g.save)}')
    g = start('three', 1, ['--slot', '3'], fresh=False)
    try: P.expect(g.mario('numStars', 'h') == 1, 'the star is missing when file 3 is started again')
    finally: g.close()
    g = start('three', 1, ['--slot', '2'], fresh=False)
    try: P.expect(g.mario('numStars', 'h') == 0, "file 2 shows file 3's star")
    finally: g.close()
    return 'file 3 saves and reopens, and the other files stay empty'


def bad_slot():
    for args in (['--slot', '5'], ['--slot', '0'], ['--slot', '1x'], ['--slot']):
        p = subprocess.Popen([drive.EXE, '--savepath', OUT, *args], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
        try: err = p.communicate(timeout=5)[1]
        except subprocess.TimeoutExpired: p.kill(); raise RuntimeError(f'{args} started the game')
        P.expect(p.returncode == 2 and b'--slot' in err, f'{args} exit {p.returncode}')
    return 'a file number that does not exist is refused'


if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    sys.exit(P.run_parts((no_choice, file_three, bad_slot)))
