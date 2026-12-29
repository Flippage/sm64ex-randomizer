"""Runs a program on a desktop of its own that is never shown, without sound, so tests don't get in the way of whoever uses the PC.

Everything the program starts goes there too, and is closed with it. The play tests do this by themselves.
Set RANDO_SHOW=1 to watch them instead.

Usage: python tests/rando/unseen.py [--own-clipboard] <program> [arguments]
With a clipboard of its own, Windows gives it room for only a few windows and won't show its file window.
"""
import ctypes as C, ctypes.wintypes as W, msvcrt, os, subprocess, sys

MARK = 'RANDO_UNSEEN'  # set for programs that are there already


class Startup(C.Structure):
    _fields_ = [('cb', W.DWORD), ('r1', W.LPWSTR), ('desktop', W.LPWSTR), ('title', W.LPWSTR), ('place', W.DWORD * 7), ('flags', W.DWORD),
                ('show', W.WORD), ('cb2', W.WORD), ('r2', C.c_void_p), ('stdin', W.HANDLE), ('stdout', W.HANDLE), ('stderr', W.HANDLE)]


class Started(C.Structure):
    _fields_ = [('process', W.HANDLE), ('thread', W.HANDLE), ('pid', W.DWORD), ('tid', W.DWORD)]


def run(command, own_clipboard=False):
    """Runs it to its end and returns its exit code."""
    k, u = C.WinDLL('kernel32', use_last_error=True), C.WinDLL('user32', use_last_error=True)
    for f in (k.CreateJobObjectW, u.CreateDesktopW, u.CreateWindowStationW): f.restype = W.HANDLE
    def need(ok):
        if not ok: raise C.WinError(C.get_last_error())
        return ok
    station = ''
    if own_clipboard:  # a window station has one. It goes away with this process, as the desktop does.
        at, name, size = W.HANDLE(need(u.CreateWindowStationW(None, 0, 0x10000000, None))), C.create_unicode_buffer(200), W.DWORD()  # GENERIC_ALL
        need(u.SetProcessWindowStation(at))
        need(u.GetUserObjectInformationW(at, 2, name, C.sizeof(name), C.byref(size)))
        station = name.value + '\\'
    desktop = f'sm64-rando-tests-{os.getpid()}'
    need(u.CreateDesktopW(desktop, None, None, 0, 0x10000000, None))
    job, limits = need(k.CreateJobObjectW(None, None)), (C.c_byte * 144)()
    C.c_uint32.from_buffer(limits, 16).value = 0x2000  # JOB_OBJECT_LIMIT_KILL_ON_JOB_CLOSE
    need(k.SetInformationJobObject(W.HANDLE(job), 9, limits, len(limits)))
    out = []
    for stream in (sys.stdout, sys.stderr):
        stream.flush(); h = msvcrt.get_osfhandle(stream.fileno()); os.set_handle_inheritable(h, True); out.append(h)
    start, started = Startup(cb=C.sizeof(Startup), desktop=station + desktop, flags=0x100, stdout=out[0], stderr=out[1]), Started()
    os.environ[MARK] = '1'
    os.environ['SDL_AUDIODRIVER'] = 'dummy'  # no sound either: SDL plays it to nowhere
    line = C.create_unicode_buffer(subprocess.list2cmdline(command))
    need(k.CreateProcessW(None, line, None, None, True, 0x4, None, None, C.byref(start), C.byref(started)))  # CREATE_SUSPENDED
    need(k.AssignProcessToJobObject(W.HANDLE(job), W.HANDLE(started.process)))
    k.ResumeThread(W.HANDLE(started.thread))
    while k.WaitForSingleObject(W.HANDLE(started.process), 200) == 0x102: pass  # so that Ctrl+C works
    code = W.DWORD()
    k.GetExitCodeProcess(W.HANDLE(started.process), C.byref(code))
    return code.value


def again():
    """Starts the running script over, out of sight, unless it is already or you want to watch."""
    if not os.environ.get(MARK) and not os.environ.get('RANDO_SHOW'): sys.exit(run([sys.executable, *sys.argv]))


if __name__ == '__main__':
    own = sys.argv[1] == '--own-clipboard'
    sys.exit(run(sys.argv[2:] if own else sys.argv[1:], own))
