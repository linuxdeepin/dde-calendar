#!/usr/bin/env python3
"""AT-SPI verification and interaction helpers for dde-calendar AT suites.

The suite file delegates visibility/state/combo checks to this helper because:
- YouQu's `assert_element` is an existence check (`require_visible=False`), so
  hidden stale nodes can satisfy it;
- DTK combo popups expose real items only when they are actually visible;
- `TimeJumpDialog` is a floating popup whose AT-SPI nodes have zero extents.
"""
from __future__ import annotations

import argparse
import random
import subprocess
import sys
import time
from pathlib import Path


def app_node():
    import pyatspi

    desktop = pyatspi.Registry.getDesktop(0)
    for i in range(desktop.get_child_count()):
        candidate = desktop.get_child_at_index(i)
        if "calendar" in (candidate.get_name() or "").lower():
            return candidate
    raise RuntimeError("dde-calendar application not found in AT-SPI")


def walk(node, depth: int = 0):
    if depth > 60:
        return
    try:
        yield node
    except Exception:
        return
    try:
        count = node.get_child_count()
    except Exception:
        return
    for i in range(count):
        try:
            child = node.get_child_at_index(i)
        except Exception:
            continue
        yield from walk(child, depth + 1)


def aid(node) -> str:
    try:
        return node.get_accessible_id() or ""
    except Exception:
        return ""


def state_set(node):
    try:
        return node.get_state_set()
    except Exception:
        return None


def showing(node) -> bool:
    import pyatspi

    states = state_set(node)
    if states is None:
        return False
    try:
        return states.contains(pyatspi.STATE_SHOWING)
    except Exception:
        return False


def extents(node) -> tuple[int, int, int, int]:
    import pyatspi

    try:
        e = node.get_extents(pyatspi.DESKTOP_COORDS)
        return (int(e.x), int(e.y), int(e.width), int(e.height))
    except Exception:
        return (0, 0, 0, 0)


def is_visible(node) -> bool:
    if not showing(node):
        return False
    x, y, w, h = extents(node)
    # Hidden combo-list items often report showing=True with (0, 0, 640, 28).
    return (x + y) > 0 and w > 0 and h > 0


def xclick(node) -> tuple[int, int]:
    x, y, w, h = extents(node)
    if w <= 0 or h <= 0:
        raise RuntimeError(f"invalid extents for {aid(node) or node.get_name()}: {(x, y, w, h)}")
    cx, cy = x + w // 2, y + h // 2
    subprocess.run(
        ["xdotool", "mousemove", str(cx), str(cy), "sleep", "0.1", "click", "1"],
        check=False,
        timeout=10,
    )
    return cx, cy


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


def find_by_aid(app, suffix: str, visible_only: bool = True):
    for node in walk(app):
        if aid(node) == suffix or aid(node).endswith("." + suffix):
            if not visible_only or is_visible(node):
                return node
    return None


def cmd_visible_label(args) -> int:
    text = args.text if args.text is not None else args.text_opt
    if not text:
        print("visible-label requires text (positional or --text)", file=sys.stderr)
        return 2
    app = app_node()
    candidates = []
    for node in walk(app):
        try:
            name = node.get_name() or ""
            role = node.get_role_name() or ""
        except Exception:
            continue
        if args.role and role != args.role:
            continue
        matched = text in name if args.contains else name == text
        if not matched:
            continue
        if is_visible(node):
            print(f"visible label ok: role={role} name={name!r} extents={extents(node)}")
            return 0
        candidates.append((role, name, showing(node), extents(node)))
    print(
        f"visible label not found: text={text!r} role={args.role!r} "
        f"non-visible candidates={candidates[:5]}",
        file=sys.stderr,
    )
    return 1


def cmd_no_visible_text(args) -> int:
    app = app_node()
    hits = []
    for node in walk(app):
        try:
            name = node.get_name() or ""
            role = node.get_role_name() or ""
        except Exception:
            continue
        if args.role and role != args.role:
            continue
        if args.text in name and is_visible(node):
            hits.append((role, name, extents(node)))
    if hits:
        print(f"unexpected visible text {args.text!r}: {hits[:5]}", file=sys.stderr)
        return 1
    print(f"no visible text contains {args.text!r}")
    return 0


def cmd_visible_aid(args) -> int:
    app = app_node()
    node = find_by_aid(app, args.aid)
    if node is None:
        print(f"element not visible: {args.aid}", file=sys.stderr)
        return 1
    print(f"visible aid ok: {args.aid} name={node.get_name()!r} extents={extents(node)}")
    return 0


def cmd_no_visible_aid(args) -> int:
    app = app_node()
    node = find_by_aid(app, args.aid)
    if node is not None:
        print(f"element should not be visible: {args.aid} extents={extents(node)}", file=sys.stderr)
        return 1
    print(f"not visible: {args.aid}")
    return 0


def cmd_state(args) -> int:
    import pyatspi

    app = app_node()
    node = find_by_aid(app, args.aid)
    if node is None:
        print(f"element not found/visible: {args.aid}", file=sys.stderr)
        return 1
    state_name = "STATE_" + args.state.upper()
    if not hasattr(pyatspi, state_name):
        raise RuntimeError(f"unknown AT-SPI state: {args.state}")
    states = state_set(node)
    ok = bool(states and states.contains(getattr(pyatspi, state_name)))
    print(f"{args.aid} state {args.state}={ok} extents={extents(node)}")
    return 0 if ok and is_visible(node) else 1


def _node_text(node) -> str:
    parts = []
    try:
        parts.append(node.get_name() or "")
    except Exception:
        pass
    try:
        parts.append(node.queryText().getText(0, -1) or "")
    except Exception:
        pass
    return "\n".join(p for p in parts if p)


def cmd_text_contains(args) -> int:
    app = app_node()
    node = find_by_aid(app, args.aid)
    if node is None:
        print(f"element not found/visible: {args.aid}", file=sys.stderr)
        return 1
    text = _node_text(node)
    ok = args.substring in text
    print(f"{args.aid} text={text!r} contains={ok}")
    return 0 if ok else 1


def cmd_set_title(args) -> int:
    activate_window()
    app = app_node()
    node = find_by_aid(app, "ScheduleTitleEdit")
    if node is None:
        print("ScheduleTitleEdit not visible", file=sys.stderr)
        return 1
    suffix = str(random.randint(100, 999))
    title = f"{args.prefix}{suffix}"
    xclick(node)
    time.sleep(0.2)
    subprocess.run(["xdotool", "key", "ctrl+a"], check=False, timeout=10)
    subprocess.run(["xdotool", "type", "--delay", "50", title], check=False, timeout=15)
    time.sleep(0.3)
    actual = ""
    try:
        actual = node.queryText().getText(0, -1) or ""
    except Exception:
        actual = node.get_name() or ""
    if title not in actual:
        print(f"title not applied: expected={title!r} actual={actual!r}", file=sys.stderr)
        return 1
    if args.state_file:
        Path(args.state_file).write_text(title, encoding="utf-8")
    print(f"schedule title set: {title}")
    return 0


def cmd_select_combo(args) -> int:
    app = app_node()
    combo = find_by_aid(app, args.aid)
    if combo is None:
        print(f"combo not visible: {args.aid}", file=sys.stderr)
        return 1
    before = combo.get_name() or ""

    def find_option(current_app):
        for node in walk(current_app):
            try:
                role = node.get_role_name() or ""
                name = node.get_name() or ""
            except Exception:
                continue
            if role not in ("list item", "menu item", "check menu item"):
                continue
            if not is_visible(node):
                continue
            if args.option_aid_contains and args.option_aid_contains not in aid(node):
                continue
            matched = args.option in name if args.contains else name == args.option
            if matched:
                return node
        return None

    option = None
    # The first click may only focus the dialog window (e.g. after an AT-SPI
    # query); retry once so the combo popup is actually opened.
    for attempt in range(2):
        combo = find_by_aid(app, args.aid)
        if combo is None:
            break
        xclick(combo)
        time.sleep(args.wait if attempt == 0 else 0.5)
        app = app_node()
        option = find_option(app)
        if option is not None:
            break
    if option is None:
        print(
            f"option not found: combo={args.aid} option={args.option!r} "
            f"aid_filter={args.option_aid_contains!r}",
            file=sys.stderr,
        )
        return 1
    xclick(option)
    time.sleep(0.8)
    app = app_node()
    combo_after = find_by_aid(app, args.aid)
    after = (combo_after.get_name() or "") if combo_after else ""
    if args.expect_changed:
        ok = bool(after) and after != before
        expect_desc = f"changed from {before!r}"
    else:
        expected = args.expect if args.expect is not None else args.option
        ok = expected in after if args.contains else after == expected
        expect_desc = repr(expected)
    print(
        f"select {args.aid}: option={args.option!r} before={before!r} "
        f"after={after!r} expect={expect_desc} ok={ok}"
    )
    return 0 if ok else 1


def cmd_change_time(args) -> int:
    app = app_node()
    node = find_by_aid(app, args.aid)
    if node is None:
        print(f"time field not visible: {args.aid}", file=sys.stderr)
        return 1
    before = node.get_name() or ""
    xclick(node)
    time.sleep(0.3)
    subprocess.run(["xdotool", "key", args.key], check=False, timeout=10)
    time.sleep(0.4)
    app = app_node()
    node_after = find_by_aid(app, args.aid)
    after = (node_after.get_name() or "") if node_after else ""
    ok = bool(after) and after != before
    print(f"change-time {args.aid}: before={before!r} key={args.key!r} after={after!r} ok={ok}")
    return 0 if ok else 1


def _search_title(args) -> int:
    activate_window()
    title = args.title or ""
    if args.title_file:
        p = Path(args.title_file)
        if not p.is_file():
            print(f"title state file missing: {p}", file=sys.stderr)
            return 1
        title = p.read_text(encoding="utf-8").strip()
    if not title:
        print("search title is empty", file=sys.stderr)
        return 1
    app = app_node()
    search = find_by_aid(app, "SearchEdit")
    if search is None:
        print("SearchEdit not visible", file=sys.stderr)
        return 1
    xclick(search)
    time.sleep(0.2)
    subprocess.run(["xdotool", "key", "ctrl+a"], check=False, timeout=10)
    subprocess.run(["xdotool", "type", "--delay", "50", title], check=False, timeout=15)
    time.sleep(0.2)
    subprocess.run(["xdotool", "key", "Return"], check=False, timeout=10)
    time.sleep(2.0)
    app = app_node()
    grad = find_by_aid(app, "GradientItemList")
    if grad is None:
        print("GradientItemList not visible", file=sys.stderr)
        return 1
    items = []
    for node in walk(grad):
        try:
            if (node.get_role_name() or "") == "list item" and is_visible(node):
                items.append(node)
        except Exception:
            continue
    print(f"search {title!r}: visible list items={len(items)}")
    if len(items) < 2:
        print("search result incomplete: expected date header + schedule item", file=sys.stderr)
        return 1
    return 0


def cmd_search(args) -> int:
    return _search_title(args)


def cmd_hover_result(args) -> int:
    activate_window()
    app = app_node()
    grad = find_by_aid(app, "GradientItemList")
    if grad is None:
        print("GradientItemList not visible", file=sys.stderr)
        return 1
    items = []
    for node in walk(grad):
        try:
            if (node.get_role_name() or "") == "list item" and is_visible(node):
                items.append(node)
        except Exception:
            continue
    if len(items) < 2:
        print(f"search result incomplete for hover: visible list items={len(items)}", file=sys.stderr)
        return 1
    target = items[-1]
    x, y, w, h = extents(target)
    hx, hy = x + w // 2, y + h // 2
    subprocess.run(["xdotool", "mousemove", str(hx), str(hy)], check=False, timeout=10)
    time.sleep(2.2)
    print(f"hovered schedule item at {hx},{hy} for tooltip")
    return 0


def cmd_tooltip_contains(args) -> int:
    app = app_node()
    tips = []
    for node in walk(app):
        try:
            role = node.get_role_name() or ""
            name = node.get_name() or ""
        except Exception:
            continue
        if role == "tool tip" and is_visible(node):
            tips.append(name)
    if not tips:
        print("no visible tooltip", file=sys.stderr)
        return 1
    text = "\n".join(tips)
    missing = [sub for sub in args.substring if sub not in text]
    if missing:
        print(f"tooltip missing {missing!r}; visible tips={tips!r}", file=sys.stderr)
        return 1
    print(f"tooltip ok: {tips!r}")
    return 0


def cmd_search_hover(args) -> int:
    rc = _search_title(args)
    if rc:
        return rc
    return cmd_hover_result(args)


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser()
    sub = parser.add_subparsers(dest="cmd", required=True)

    p = sub.add_parser("visible-label")
    p.add_argument("text", nargs="?")
    p.add_argument("--text", dest="text_opt", default=None)
    p.add_argument("--role", default="")
    p.add_argument("--contains", action="store_true")
    p.set_defaults(func=cmd_visible_label)

    p = sub.add_parser("no-visible-text")
    p.add_argument("text")
    p.add_argument("--role", default="")
    p.set_defaults(func=cmd_no_visible_text)

    p = sub.add_parser("visible-aid")
    p.add_argument("--aid", required=True)
    p.set_defaults(func=cmd_visible_aid)

    p = sub.add_parser("no-visible-aid")
    p.add_argument("--aid", required=True)
    p.set_defaults(func=cmd_no_visible_aid)

    p = sub.add_parser("state")
    p.add_argument("--aid", required=True)
    p.add_argument("--state", required=True)
    p.set_defaults(func=cmd_state)

    p = sub.add_parser("text-contains")
    p.add_argument("--aid", required=True)
    p.add_argument("substring")
    p.set_defaults(func=cmd_text_contains)

    p = sub.add_parser("set-title")
    p.add_argument("--prefix", required=True)
    p.add_argument("--state-file", default="")
    p.set_defaults(func=cmd_set_title)

    p = sub.add_parser("select-combo")
    p.add_argument("--aid", required=True)
    p.add_argument("--option", required=True)
    p.add_argument("--option-aid-contains", default="")
    p.add_argument("--expect", default=None)
    p.add_argument("--contains", action="store_true")
    p.add_argument("--expect-changed", action="store_true")
    p.add_argument("--wait", type=float, default=0.8)
    p.set_defaults(func=cmd_select_combo)

    p = sub.add_parser("change-time")
    p.add_argument("--aid", required=True)
    p.add_argument("--key", default="Down")
    p.set_defaults(func=cmd_change_time)

    p = sub.add_parser("tooltip-contains")
    p.add_argument("--substring", action="append", required=True)
    p.set_defaults(func=cmd_tooltip_contains)

    for name, func in (("search", cmd_search), ("search-hover", cmd_search_hover), ("hover-result", cmd_hover_result)):
        p = sub.add_parser(name)
        if name != "hover-result":
            p.add_argument("--title", default="")
            p.add_argument("--title-file", default="")
        p.set_defaults(func=func)

    return parser


def main() -> int:
    args = build_parser().parse_args()
    return args.func(args)


if __name__ == "__main__":
    raise SystemExit(main())
