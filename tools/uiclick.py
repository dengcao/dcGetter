"""Drive the dcGetter window with real mouse input via SendInput.

    python tools/uiclick.py <client_x> <client_y>

PostMessage-based synthetic clicks often do not work because the window is
not focused and some code paths check the real cursor position.  SendInput
moves the actual pointer, so this exercises the same path a user does.
"""
import ctypes
import sys
import time
from ctypes import wintypes

user32 = ctypes.windll.user32

INPUT_MOUSE = 0
MOUSEEVENTF_MOVE = 0x0001
MOUSEEVENTF_ABSOLUTE = 0x8000
MOUSEEVENTF_LEFTDOWN = 0x0002
MOUSEEVENTF_LEFTUP = 0x0004


class MOUSEINPUT(ctypes.Structure):
    _fields_ = [("dx", ctypes.c_long), ("dy", ctypes.c_long),
                ("mouseData", wintypes.DWORD), ("dwFlags", wintypes.DWORD),
                ("time", wintypes.DWORD),
                ("dwExtraInfo", ctypes.POINTER(ctypes.c_ulong))]


class INPUT(ctypes.Structure):
    class _U(ctypes.Union):
        _fields_ = [("mi", MOUSEINPUT)]
    _anonymous_ = ("u",)
    _fields_ = [("type", wintypes.DWORD), ("u", _U)]


def move_to(x, y):
    sw = user32.GetSystemMetrics(0)
    sh = user32.GetSystemMetrics(1)
    inp = INPUT()
    inp.type = INPUT_MOUSE
    inp.mi.dx = int(x * 65536 / sw)
    inp.mi.dy = int(y * 65536 / sh)
    inp.mi.dwFlags = MOUSEEVENTF_MOVE | MOUSEEVENTF_ABSOLUTE
    user32.SendInput(1, ctypes.byref(inp), ctypes.sizeof(INPUT))


def click():
    for flag in (MOUSEEVENTF_LEFTDOWN, MOUSEEVENTF_LEFTUP):
        inp = INPUT()
        inp.type = INPUT_MOUSE
        inp.mi.dwFlags = flag
        user32.SendInput(1, ctypes.byref(inp), ctypes.sizeof(INPUT))
        time.sleep(0.06)


def main(cx, cy):
    hwnd = user32.FindWindowW("dcGetterGuiWnd", None)
    if not hwnd:
        print("window not found")
        return 1

    user32.SetForegroundWindow(hwnd)
    time.sleep(0.4)

    pt = wintypes.POINT(cx, cy)
    user32.ClientToScreen(hwnd, ctypes.byref(pt))
    print("screen %d,%d" % (pt.x, pt.y))

    move_to(pt.x, pt.y)
    time.sleep(0.35)
    click()
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(int(sys.argv[1]), int(sys.argv[2])))
