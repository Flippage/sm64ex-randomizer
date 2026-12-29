"""Plays with saving going wrong: locked, cut short and damaged files, and the title screen's demos.

Usage: python tests/rando/play_saves.py <folder for pictures and saves> [test names]
"""
import concurrent.futures as F
import contextlib, ctypes as C, os, shutil, struct, sys, time
import drive, play_basics as P, play_extras as X, play_keep as K, play_run as R

WF = (24, 2)
CANNON_OPEN = 0x80
drive.k32.CreateFileW.restype = C.c_void_p


def stars_file(save, ending='bin'): return os.path.join(save, f'sm64_save_file.{ending}')


@contextlib.contextmanager
def locked(path):
    """Nobody else can open the file meanwhile, as when another program is busy with it."""
    h = drive.k32.CreateFileW(C.c_wchar_p(path), 0x80000000, 0, None, 3, 0, None)
    P.expect(h not in (None, C.c_void_p(-1).value), "couldn't lock the file")
    try: yield
    finally: drive.k32.CloseHandle(C.c_void_p(h))


def with_stars(name):
    """A folder where files 1 and 2 have a run and a star each."""
    save = R.folder(name)
    for slot in '12': R.play(save, ['--slot', slot, '--new', R.CODE], 2)
    R.add_star(save, 1); R.add_star(save, 2)
    return save


def stars(save, slot):
    seen = []
    R.play(save, ['--slot', str(slot), '--continue'], 2, lambda g: seen.append(g.mario('numStars', 'h')))
    return seen[0]


def locked_at_the_start():
    save = with_stars('locked')
    before = open(stars_file(save), 'rb').read()
    with locked(stars_file(save)):
        said, code = drive.refused(save, ['--slot', '1', '--continue'], timeout=12)
    P.expect(code == 2 and 'stars' in said, f'exit {code}, said {said!r}')
    P.expect(open(stars_file(save), 'rb').read() == before, 'the file was changed')
    P.expect(stars(save, 1) == 1, 'the star is gone afterwards')
    return "a star file that can't be read is left alone, and the game says so"


def coins_locked_at_the_start():
    """With a backup that lacks the last coin, and with no backup at all."""
    save = R.folder('locked_coins')
    R.play(save, ['--slot', '1', '--new', K.KEEP], 2)
    main, bak = (os.path.join(save, f'slot1.progress{e}') for e in ('', '.bak'))
    K.write_progress(save, [(1, 0, 1, 1, 0)]); shutil.move(main, bak)
    K.write_progress(save, [(1, 0, 1, 1, 0), (2, 0, 1, 1, 0)])
    whole = open(main, 'rb').read()
    for backup in (True, False):
        if not backup: os.remove(bak)
        with locked(main): said, code = drive.refused(save, ['--slot', '1', '--continue'], timeout=12)
        P.expect(code == 2 and 'coins' in said, f'backup {backup}: exit {code}, said {said!r}')
        P.expect(open(main, 'rb').read() == whole, 'the file was changed')
    return "a coin file that can't be read is left alone, and the game says so"


def damaged_files():
    save = with_stars('damaged')
    good = open(stars_file(save), 'rb').read()
    broken = bytearray(good); broken[112:224] = b'\x55' * 112  # both copies of file 2
    for what, data in (('cut short', good[:100]), ('empty', b''), ('missing', None), ('file 2 damaged', bytes(broken))):
        open(stars_file(save, 'bak'), 'wb').write(good)
        if data is None: os.remove(stars_file(save))
        else: open(stars_file(save), 'wb').write(data)
        P.expect((stars(save, 1), stars(save, 2)) == (1, 1), f'{what}: stars were lost')
    os.remove(stars_file(save, 'bak'))
    open(stars_file(save), 'wb').write(bytes(broken))
    P.expect(stars(save, 1) == 1, "file 1 lost its star to file 2's damage")
    P.expect(open(stars_file(save, 'old'), 'rb').read() == bytes(broken), 'the damaged file was not kept')
    open(stars_file(save), 'wb').write(b'short'); os.path.exists(stars_file(save, 'bak')) and os.remove(stars_file(save, 'bak'))
    said, code = drive.refused(save, ['--slot', '1', '--continue'], timeout=12)
    P.expect(code == 2 and 'stars' in said and open(stars_file(save), 'rb').read() == b'short', f'exit {code}, said {said!r}')
    return 'damaged and missing star files come back from the backup'


def cannon_byte(save):
    try: return open(stars_file(save), 'rb').read()[12 + WF[1]] & CANNON_OPEN
    except PermissionError: return 0


def open_cannon(g):
    K.go(g, 1, *WF)
    buddy = X.first(g, 'bhvBobombBuddyOpensCannon')
    x, y, z = g.obj(buddy, 'oPosX', '3f')
    g.place(x, y, z + 130, -0x8000); time.sleep(0.6)
    g.press('b')
    end = time.time() + 45
    while not X.first(g, 'bhvCannon'):
        P.expect(time.time() < end, 'the cannon never opened')
        if g.r('gDialogID', 'h') != -1: g.press('a', after=0.15)
        time.sleep(0.02)


def cannon_is_saved():
    g = X.game('cannon_saved', 0, X.SKIP_CANNON)
    try:
        open_cannon(g)
        g.wait(lambda: cannon_byte(g.save), 3, 'the open cannon to be saved')
        P.expect(os.path.getsize(stars_file(g.save, 'bak')) == 512, 'no backup')
    finally: g.close()
    return 'an opened cannon is saved at once, with a backup of the file before it'


def saves_again():
    g = X.game('saves_again', 1, X.SKIP_CANNON)
    try:
        with locked(stars_file(g.save)):
            open_cannon(g); time.sleep(3)
        g.wait(lambda: cannon_byte(g.save), 8, 'the save to be tried again')
    finally: g.close()
    return 'a save that fails is tried again until it works'


def take_a_coin(g):
    coin = next(c for c in K.coins(g, 'bhvRedCoin').values() if not c.spent)
    x, y, z = g.obj(coin.at, 'oPosX', '3f')
    def on_it(): K.settle(g); g.place(x, y - 20, z); return g.obj(coin.at, 'coinSpent', 'B') or not g.obj(coin.at, 'activeFlags', 'h') & 1
    g.wait(on_it, 5, 'a red coin to be taken')


def coins_file(g):
    path = os.path.join(g.save, 'slot1.progress')
    if not os.path.exists(path): K.write_progress(g.save, [])
    return path


def busy_while_playing():
    """Another program holds both files for ten seconds, while Mario takes coins and opens a cannon."""
    g = X.game('busy_playing', 0, X.SKIP_CANNON)
    try:
        K.go(g, 1, *WF)
        with locked(coins_file(g)), locked(stars_file(g.save)):
            take_a_coin(g); take_a_coin(g); coins = K.count(g)
            open_cannon(g)
            for _ in range(20):
                before = g.r('gGlobalTimer', 'I'); time.sleep(0.5)
                P.expect(g.p.poll() is None and g.r('gGlobalTimer', 'I') - before > 10, 'the game closed or stopped')
        P.expect(coins >= 2, f'{coins} coins')
        g.wait(lambda: cannon_byte(g.save), 8, 'the cannon to be saved')
        g.wait(lambda: sum(r[3] for r in K.read_progress(g.save)) >= coins, 8, 'the coins to be saved')
    finally: g.close()
    return 'the game keeps running while its files are busy, and saves everything afterwards'


def box_of(g):
    found = []
    @C.WINFUNCTYPE(C.c_int, C.c_void_p, C.c_void_p)
    def look(h, _):
        pid, name = C.c_ulong(), C.create_unicode_buffer(20)
        drive.u32.GetWindowThreadProcessId(C.c_void_p(h), C.byref(pid)); drive.u32.GetClassNameW(C.c_void_p(h), name, 20)
        if pid.value == g.p.pid and name.value == '#32770': found.append(h)
        return True
    drive.u32.EnumWindows(look, 0)
    return found


def busy_when_closing():
    """A coin taken just before closing, with its file busy for a moment, and for longer."""
    for long in (False, True):
        g = X.game(f'busy_closing_{long}', 0, 0)
        try:
            K.go(g, 1, *WF)
            with locked(coins_file(g)):
                take_a_coin(g); coins = K.count(g)
                drive.u32.PostMessageW(C.c_void_p(g.wnd), 0x10, 0, 0)
                if long:
                    end = time.time() + 8
                    while not box_of(g):
                        P.expect(g.p.poll() is None and time.time() < end, 'the game closed without saving or saying so')
                        time.sleep(0.05)
                else: time.sleep(0.5)
            if long: drive.u32.PostMessageW(C.c_void_p(box_of(g)[0]), 0x111, 4, 0)  # Retry
            P.expect(g.p.wait(8) == 0, f'exit {g.p.returncode}')
            saved = sum(r[3] for r in K.read_progress(g.save))
            P.expect(saved == coins > 0, f'{saved} of {coins} coins saved')
        finally: g.close()
    return 'closing waits for a busy file, then asks, and the last coin is saved'


def watch_demos(name, x, demos):
    """Lets the title screen's demos take coins and stars. Returns what they took."""
    g = drive.Game(R.folder(name), size=(320, 180), args=['--slot', '1', '--new', R.CODE], pos=(x, 60))
    try:
        g.wait(lambda: g.r('D_U_801A7C34', 'h') == 0, 30, 'the title screen')
        before, took = (g.saved(), open(stars_file(g.save), 'rb').read()), []
        def demo_over(): g.wait(lambda: not g.r('gCurrDemoInput', 'Q'), 60, 'the end of the demo')
        for demo in demos:
            time.sleep(4)  # the title screen fades in
            g.w('gDemoInputListID', 'H', demo); g.w('gDemoCountdown', 'H', 790)
            g.wait(lambda: g.r('gCurrDemoInput', 'Q'), 25, f'demo {demo}')
            time.sleep(1.5)
            g.wait(lambda: any(g.objects('bhvMario')), 10, f'Mario in demo {demo}')
            for bhv in ('bhvYellowCoin', 'bhvRedCoin', 'bhvCoinFormationSpawn', 'bhvStar'):
                for at in list(g.objects(bhv))[:2]:
                    x, y, z = g.obj(at, 'oPosX', '3f')
                    for _ in range(6):
                        if not g.r('gCurrDemoInput', 'Q') or not g.obj(at, 'activeFlags', 'h') & 1: break
                        g.place(x, y - 40, z); time.sleep(0.05)
                    if not g.obj(at, 'activeFlags', 'h') & 1: took.append(bhv)
            demo_over()
        time.sleep(2)
        P.expect((g.saved(), open(stars_file(g.save), 'rb').read()) == before, f'stars: {before[0]} became {g.saved()}')
        P.expect(not K.read_progress(g.save), f'{len(K.read_progress(g.save))} coins saved')
    finally: g.close()
    return took


def demos_save_nothing():
    with F.ThreadPoolExecutor(3) as ex:
        took = sum(ex.map(watch_demos, ('demos_a', 'demos_b', 'demos_c'), (100, 450, 800), ((0, 1), (2, 3), (4, 5, 6))), [])
    P.expect({'bhvStar'} < set(took), f'the test took only {set(took)}')
    return f'seven demos took {len(took)} coins and stars, and nothing was saved'


def closed_in_a_demo():
    """A star that couldn't be saved yet, when the game is closed while the title screen plays a demo."""
    g = drive.Game(R.folder('closed_in_a_demo'), size=(320, 180), args=['--slot', '1', '--new', R.CODE], pos=(450, 260))
    try:
        g.wait(lambda: g.r('D_U_801A7C34', 'h') == 0, 30, 'the title screen')
        time.sleep(4)
        g.w('gDemoCountdown', 'H', 790)
        g.wait(lambda: g.r('gCurrDemoInput', 'Q'), 25, 'a demo')
        time.sleep(1.5)
        g.w('gSaveBuffer', 'B', 1 << 5, off=12 + 1)  # a star in course 2, as after a save that failed
        g.w('sFileToRetry', 'i', 1)
        P.expect(g.r('gCurrDemoInput', 'Q'), 'the demo is over already')
        drive.u32.PostMessageW(C.c_void_p(g.wnd), 0x10, 0, 0)
        end = time.time() + 8
        while g.p.poll() is None:
            P.expect(not box_of(g) and time.time() < end, "the star can't be saved")
            time.sleep(0.05)
        with open(stars_file(g.save), 'rb') as f: P.expect(f.read()[12 + 1] == 1 << 5, 'the star is not in the file')
    finally: g.close()
    return 'a star still waiting to be saved is saved when the game closes during a demo'


def castle_is_saved():
    """What changes in the castle only marks the stars as changed. The original saves it with the next star."""
    save, moat = with_stars('castle'), 0x200
    def drain(g):
        at = g.i['SaveFile.flags']
        g.w('gSaveBuffer', 'I', g.r('gSaveBuffer', 'I', at) | moat, off=at)
        g.w('gSaveFileModified', 'b', 1)
    R.play(save, ['--slot', '1', '--continue'], 2, drain)
    seen = []
    R.play(save, ['--slot', '1', '--continue'], 2, lambda g: seen.append((g.saved()[0] & moat, g.mario('numStars', 'h'))))
    P.expect(seen == [(moat, 1)], f'the moat and stars are {seen}')
    P.expect(stars(save, 2) == 1, 'the other file changed')
    return 'a drained moat or an opened door is still so after quitting'


TESTS = [locked_at_the_start, coins_locked_at_the_start, damaged_files, cannon_is_saved, saves_again, castle_is_saved, busy_while_playing, busy_when_closing, demos_save_nothing, closed_in_a_demo]
if __name__ == '__main__':
    os.makedirs(R.OUT, exist_ok=True)
    sys.exit(P.run_parts([t for t in TESTS if len(sys.argv) < 3 or t.__name__ in sys.argv[2:]]))
