"""Click a footer link in the dcGetter window and report what happened.

    python tools/click.py <x_offset> <y_offset>

Coordinates are relative to the window's client area.  The point is to prove
the hit testing and ShellExecuteW wiring work without a human clicking.
"""
import ctypes
import sys
import time
from ctypes import wintypes

user32 = ctypes.windll.user32

WM_MOUSEMOVE = 0x0200
WM_LBUTTONDOWN = 0x0201
WM_LBUTTONUP = 0x0202
MK_LBUTTON = 0x0001


def main(x, y):
    hwnd = user32.FindWindowW("dcGetterGuiWnd", None)
    if not hwnd:
        print("window not found")
        return 1

    # client -> screen coordinates for the synthetic click
    pt = wintypes.POINT(x, y)
    user32.ClientToScreen(hwnd, ctypes.byref(pt))
    print("clicking screen point %d,%d" % (pt.x, pt.y))

    lparam = (pt.y << 16) | (pt.x & 0xFFFF)
    user32.PostMessageW(hwnd, WM_MOUSEMOVE, 0, lparam)
    time.sleep(0.15)
    user32.PostMessageW(hwnd, WM_LBUTTONDOWN, MK_LBUTTON, lparam)
    time.sleep(0.08)
    user32.PostMessageW(hwnd, WM_LBUTTONUP, 0, lparam)
    return 0


if __name__ == "__main__":
    if len(sys.argv) < 3:
        print(__doc__)
        sys.exit(2)
    sys.exit(main(int(sys.argv[1]), int(sys.argv[2])))
