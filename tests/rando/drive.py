"""Drives the real game for play tests: starts it, presses keys, reads and sets game memory, takes pictures.

It only touches the game process it started, and always uses a save folder of its own.
The games run out of sight. Set RANDO_SHOW=1 to watch.
Run tests/rando/offsets.sh after each build to refresh build/us_pc/drive.txt.
"""
import ctypes as C, ctypes.wintypes as W, os, struct, subprocess, threading, time, zlib

import unseen

unseen.again()  # nothing below runs where it would show
ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
EXE = os.environ.get('RANDO_EXE') or os.path.join(ROOT, 'build', 'us_pc', 'sm64.us.f3dex2e.exe')
k32, u32 = C.WinDLL('kernel32', use_last_error=True), C.WinDLL('user32')
u32.SetProcessDpiAwarenessContext(C.c_void_p(-4))
k32.OpenProcess.restype = C.c_void_p
MORE = os.environ.get('RANDO_ARGS', '').split()  # such as --draw-far, to run any test with it
KEYS = dict(dpad_right=0x10, a=0x26, b=0x33, start=0x39, z=0x25, r=0x22, up=0x11, down=0x1F, left=0x1E, right=0x20,
            c_up=0x148, c_down=0x150, c_left=0x14B, c_right=0x14D)  # 0x100: the key's extended bit
BASE_CONFIG = dict(fullscreen='false', vsync='true', master_volume=0,
                   key_r='0022 ffff ffff')  # G, because Windows can't be sent a right Shift

# Windows runs out of memory for more at about 60, and then they crash while they start. All the tests that run share this.
ROOM = C.c_void_p(k32.CreateSemaphoreW(None, 40, 40, 'sm64-rando-tests-games'))


class Game:
    def __init__(self, save, size=(1280, 720), exe=None, args=(), pos=(60, 60), info=None):
        exe = exe or EXE
        info = open(info or os.path.join(os.path.dirname(EXE), 'drive.txt')).read().split()
        self.i = {k: int(v) for k, v in (l.rsplit('=', 1) for l in info)}
        os.makedirs(save, exist_ok=True)
        self.save = save
        cfg = dict(BASE_CONFIG, window_x=pos[0], window_y=pos[1], window_w=size[0], window_h=size[1])
        with open(os.path.join(save, 'sm64config.txt'), 'w') as f:
            f.writelines(f'{k} {v}\n' for k, v in cfg.items())
        self.out = open(os.path.join(save, 'out.txt'), 'ab')
        k32.WaitForSingleObject(ROOM, 60000)
        self.p = subprocess.Popen([exe, '--savepath', save, *args, *MORE], stdout=self.out, stderr=self.out, env=dict(os.environ, RANDO_TELL=told(save)))
        threading.Thread(target=lambda: (self.p.wait(), k32.ReleaseSemaphore(ROOM, 1, None)), daemon=True).start()
        self.h = C.c_void_p(k32.OpenProcess(0x38, False, self.p.pid))
        self.wnd = self.wait(self._window, 20, 'window')
        self.wait(lambda: self.r('gGlobalTimer', 'I') > 10, 20, 'first frames')

    # Windows
    def _window(self):
        found = []

        @C.WINFUNCTYPE(W.BOOL, C.c_void_p, C.c_void_p)
        def cb(h, _):
            pid, kind, title = W.DWORD(), C.create_unicode_buffer(20), C.create_unicode_buffer(40)
            u32.GetWindowThreadProcessId(C.c_void_p(h), C.byref(pid))
            u32.GetClassNameW(C.c_void_p(h), kind, 20)  # graphics drivers and SDL can add windows of their own
            u32.GetWindowTextW(C.c_void_p(h), title, 40)
            if pid.value == self.p.pid and kind.value == 'SDL_app' and title.value.startswith('Super Mario 64'):
                found.append(h)
            return True
        u32.EnumWindows(cb, 0)
        return found[0] if found else None

    def key(self, name, down):
        sc = KEYS[name]
        vk = u32.MapVirtualKeyW(sc & 0xFF | (0xE000 if sc & 0x100 else 0), 3)
        u32.PostMessageW(C.c_void_p(self.wnd), 0x100 if down else 0x101, vk,
                         C.c_ssize_t(1 | sc << 16 | (0 if down else 0xC0000000)))

    def press(self, *names, hold=0.12, after=0.2):
        for n in names: self.key(n, True)
        time.sleep(hold)
        for n in names: self.key(n, False)
        time.sleep(after)

    def shot_size(self):
        r = W.RECT()
        u32.GetClientRect(C.c_void_p(self.wnd), C.byref(r))
        return r.right, r.bottom

    def shot(self, path):
        """Saves a picture. The game reads its own, since Windows doesn't draw a desktop that isn't shown."""
        if 'sym.gShotWanted' not in self.i or self.p.poll() is not None: return path  # an older game, or a closed one
        self.w('gShotWanted', 'B', 1)
        end = time.time() + 3
        while self.r('gShotWanted', 'B'):
            if time.time() > end: return path  # it hangs
            time.sleep(0.01)
        w, h = self.r('gShotSize', '2i')
        px = self.raw(self.r('gShot', 'Q'), w * h * 3)
        raw = b''.join(b'\0' + px[y * w * 3:(y + 1) * w * 3] for y in reversed(range(h)))
        chunk = lambda t, d: struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d))
        with open(path, 'wb') as f:
            f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                    + chunk(b'IDAT', zlib.compress(raw, 6)) + chunk(b'IEND', b''))
        return path

    # Memory. `at` is a symbol name or an address.
    def _addr(self, at, off=0):
        return (self.i['sym.' + at] if isinstance(at, str) else at) + off

    def raw(self, at, n, off=0):
        b = C.create_string_buffer(n)
        if not k32.ReadProcessMemory(self.h, C.c_void_p(self._addr(at, off)), b, C.c_size_t(n), None):
            raise RuntimeError(f'game stopped (exit code {self.p.poll()})')
        return b.raw

    def r(self, at, fmt, off=0):
        v = struct.unpack('<' + fmt, self.raw(at, struct.calcsize('<' + fmt), off))
        return v[0] if len(v) == 1 else v

    def w(self, at, fmt, *v, off=0):
        b = struct.pack('<' + fmt, *v)
        assert k32.WriteProcessMemory(self.h, C.c_void_p(self._addr(at, off)), b, C.c_size_t(len(b)), None)

    # Game
    def mario(self, field, fmt): return self.r('gMarioStates', fmt, self.i['MarioState.' + field])

    def set_mario(self, field, fmt, *v): self.w('gMarioStates', fmt, *v, off=self.i['MarioState.' + field])

    def level(self): return self.r('gCurrLevelNum', 'h')

    def place(self, x, y, z, yaw=None):
        """Puts Mario at a point, as if he had walked there."""
        self.set_mario('vel', '3f', 0, 0, 0)
        self.set_mario('pos', '3f', x, y, z)
        if yaw is not None: self.set_mario('faceAngle', '3h', 0, yaw, 0)

    def walk(self, yaw, until, timeout):
        """Holds the stick towards a compass angle, whatever the camera does, until something is true."""
        dirs = [('up',), ('up', 'left'), ('left',), ('down', 'left'), ('down',), ('down', 'right'), ('right',), ('up', 'right')]
        held, end = 0, time.time() + timeout
        for k in dirs[held]: self.key(k, True)
        while not until() and time.time() < end:
            time.sleep(0.1)
            off = (yaw - self.mario('intendedYaw', 'h')) & 0xFFFF
            want = (held + round(off / 0x2000)) % 8
            if want != held:
                for k in set(dirs[held]) - set(dirs[want]): self.key(k, False)
                for k in set(dirs[want]) - set(dirs[held]): self.key(k, True)
                held = want
        for k in dirs[held]: self.key(k, False)
        return until()

    def warp(self, level, area=1, node=0x0A):
        """Asks the game to change level, as a painting would."""
        self.w('sTransitionTimer', 'h', 15)
        self.w('sCurrPlayMode', 'h', 4)  # PLAY_MODE_CHANGE_LEVEL, before the target so it isn't dropped
        time.sleep(0.1)
        self.w('sWarpDest', 'BBBBI', 1, level, area, node, 0)

    def change_area(self, area, node=0x0A):
        """Moves to another part of the same level, as walking through its door would."""
        self.w('sTransitionTimer', 'h', 15)
        self.w('sCurrPlayMode', 'h', 3)  # PLAY_MODE_CHANGE_AREA
        time.sleep(0.1)
        self.w('sWarpDest', 'BBBBI', 2, self.level(), area, node, 0)
        self.wait(lambda: self.r('gCurrAreaIndex', 'h') == area, 10, f'area {area}')
        time.sleep(1.5)

    def objects(self, bhv):
        size, want = self.i['Object.size'], self._addr(bhv)
        pool = self.raw('gObjectPool', size * self.i['pool'])
        for n in range(self.i['pool']):
            o = pool[n * size:(n + 1) * size]
            if struct.unpack_from('<h', o, self.i['Object.activeFlags'])[0] & 1 \
                    and struct.unpack_from('<Q', o, self.i['Object.behavior'])[0] == want:
                yield self._addr('gObjectPool', n * size)

    def obj(self, addr, field, fmt): return self.r(addr, fmt, self.i['Object.' + field])

    def set_obj(self, addr, field, fmt, *v): self.w(addr, fmt, *v, off=self.i['Object.' + field])

    def saved(self, slot=0):
        """The slot as the game holds it: (flags, stars per course)."""
        at = slot * 2 * self.i['SaveFile.size']
        return (self.r('gSaveBuffer', 'I', at + self.i['SaveFile.flags']),
                list(self.raw('gSaveBuffer', 25, at + self.i['SaveFile.courseStars'])))

    def wait(self, cond, timeout, what):
        end = time.time() + timeout
        while time.time() < end:
            v = cond()
            if v: return v
            if self.p.poll() is not None: raise RuntimeError(f'game exited with {self.p.returncode} waiting for {what}')
            time.sleep(0.05)
        self.shot(os.path.join(self.save, 'stuck.png'))
        raise RuntimeError(f'timed out waiting for {what} (level {self.level()}, picture in {self.save})')

    def start_slot(self):
        """Presses Start once on the title screen, then waits until Mario can be moved."""
        self.wait(lambda: self.r('D_U_801A7C34', 'h') == 0, 30, 'the title screen')
        time.sleep(0.5)
        self.press('start')
        self.wait(lambda: self.level() == 16 and self.mario('action', 'I') == 0x0C400201, 10, 'Mario in the castle grounds')
        time.sleep(1)

    def close(self):
        """Closes the window as a player would, so settings are saved."""
        u32.PostMessageW(C.c_void_p(self.wnd), 0x10, 0, 0)
        try: self.p.wait(8)
        except subprocess.TimeoutExpired: self.p.kill()
        self.out.close()
        return self.p.returncode


def told(save):
    """An empty file for the game to say what's wrong in, as the launcher gives it, so that it opens no message box."""
    path = os.path.join(save, 'told.txt')
    open(path, 'w').close()
    return path


def refused(save, args, exe=EXE, timeout=8):
    """Starts the game expecting it to refuse. Returns what it said and the exit code."""
    path = told(save)
    p = subprocess.Popen([exe, '--savepath', save, *args], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=dict(os.environ, RANDO_TELL=path))
    try: code = p.wait(timeout)
    except subprocess.TimeoutExpired: raise RuntimeError(f'{args}: started without a message')
    finally:
        if p.poll() is None: p.kill()
    said = open(path, encoding='utf-8').read()
    if not said.startswith('stop\n'): raise RuntimeError(f'{args}: exit {code}, said {said!r}')
    return said[5:], code
