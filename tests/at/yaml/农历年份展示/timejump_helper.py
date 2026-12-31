#!/usr/bin/env python3
"""Open dde-calendar's TimeJumpDialog and enter a target date via keyboard.

The TimeJumpDialog is a Dtk DArrowRectangle floating popup.  When it is
visible on screen, its AT-SPI subtree still reports showing=False and
extents=(0,0,0,0), so YouQu's element_set_value cannot locate
YearEdit/MonthEdit/DayEdit.  Open the popup via the visible DialogIconButton
and drive the fields with the keyboard instead:

    Tab -> YearEdit -> Tab -> MonthEdit -> Tab -> DayEdit -> Tab -> JumpButton -> Return
"""
from __future__ import annotations

import argparse
import subprocess
import sys
import time


def xdo(*args: object) -> None:
    subprocess.run(["xdotool", *map(str, args)], check=True, timeout=10)


def activate_window() -> None:
    try:
        out = subprocess.run(
            ["xdotool", "search", "--onlyvisible", "--class", "dde-calendar"],
            capture_output=True,
            text=True,
            timeout=5,
            check=False,
        ).stdout.split()
        if out:
            subprocess.run(
                ["xdotool", "windowactivate", "--sync", out[0]],
                capture_output=True,
                timeout=8,
                check=False,
            )
            time.sleep(0.2)
    except Exception:
        pass


def find_showing_dialog_button():
    import pyatspi

    desktop = pyatspi.Registry.getDesktop(0)
    app = None
    for i in range(desktop.get_child_count()):
        candidate = desktop.get_child_at_index(i)
        if "calendar" in (candidate.get_name() or "").lower():
            app = candidate
            break
    if app is None:
        raise RuntimeError("dde-calendar application not found in AT-SPI")

    stack = [app]
    while stack:
        node = stack.pop()
        try:
            accessible_id = node.get_accessible_id() or ""
        except Exception:
            accessible_id = ""
        if accessible_id == "DialogIconButton" or accessible_id.endswith(".DialogIconButton"):
            try:
                if node.get_state_set().contains(pyatspi.STATE_SHOWING):
                    return node
            except Exception:
                pass
        try:
            count = node.get_child_count()
        except Exception:
            continue
        for i in range(count):
            try:
                stack.append(node.get_child_at_index(i))
            except Exception:
                continue
    raise RuntimeError("visible DialogIconButton not found")


def jump(year: int, month: int, day: int) -> None:
    import pyatspi

    activate_window()
    button = find_showing_dialog_button()
    ext = button.get_extents(pyatspi.DESKTOP_COORDS)
    if ext.width <= 0 or ext.height <= 0:
        raise RuntimeError(f"DialogIconButton has invalid extents: {ext}")
    cx = ext.x + ext.width // 2
    cy = ext.y + ext.height // 2
    xdo("mousemove", cx, cy, "sleep", 0.15, "click", 1)
    time.sleep(0.9)
    xdo("key", "Tab")
    time.sleep(0.15)
    xdo("key", "ctrl+a")
    xdo("type", "--delay", "60", str(year))
    time.sleep(0.15)
    xdo("key", "Tab")
    time.sleep(0.15)
    xdo("key", "ctrl+a")
    xdo("type", "--delay", "60", str(month))
    time.sleep(0.15)
    xdo("key", "Tab")
    time.sleep(0.15)
    xdo("key", "ctrl+a")
    xdo("type", "--delay", "60", str(day))
    time.sleep(0.15)
    xdo("key", "Tab")
    time.sleep(0.15)
    xdo("key", "Return")
    time.sleep(0.8)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("year", type=int)
    parser.add_argument("month", type=int)
    parser.add_argument("day", type=int)
    args = parser.parse_args()
    try:
        jump(args.year, args.month, args.day)
    except Exception as exc:
        print(f"timejump_helper failed: {exc}", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
