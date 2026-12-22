#!/usr/bin/env python3
# SPDX-FileCopyrightText: 2026 UnionTech Software Technology Co., Ltd.
# SPDX-License-Identifier: GPL-3.0-or-later
"""设置页“控制中心”链接跳转的确定性断言辅助脚本（V-11355 / PR #556）。

背景：`settingdialog.cpp` 中“控制中心”链接是富文本 DLabel，未设置
setObjectName/setAccessibleName，AT-SPI 只能看到整段文本（无子链接节点），
因此点击步骤仍用 visual_action。本脚本为该链接提供**确定性断言**：

  1. `monitor`：在会话总线上启动 `dbus-monitor`，只抓
     `interface=org.deepin.dde.ControlCenter1, member=ShowPage` 的 method_call，
     写入日志文件。
  2. `verify`：读取日志，解析 ShowPage 的参数：
       - 出现 `system/langAndFormat`（V24/V25+，PR #547 期望）→ PASS；
       - 出现 `datetime/region` 或 `system/datetime`（旧路径/回退）→ FAIL；
       - 超时没有任何 ShowPage 调用（链接无响应/点击未命中）→ FAIL。
  3. `check-page`：轮询 `org.deepin.dde.ControlCenter1` 的只读属性 `Page`
     （dde-control-center `ControlCenterDBusAdaptor::page()` 返回当前页面
     名称路径），断言其等于 `system/langAndFormat`。
  4. `stop`：清理监控进程。

退出码：0 通过；1 断言失败；2 环境/参数错误。
"""

from __future__ import annotations

import argparse
import os
import re
import shutil
import signal
import subprocess
import sys
import time
from pathlib import Path

CC_BUS_NAME = "org.deepin.dde.ControlCenter1"
CC_OBJECT_PATH = "/org/deepin/dde/ControlCenter1"
CC_INTERFACE = "org.deepin.dde.ControlCenter1"
CC_METHOD = "ShowPage"
CC_PAGE_PROPERTY = "Page"

DEFAULT_LOG = "/tmp/dde-calendar-at-cc-showpage.log"
DEFAULT_PIDFILE = "/tmp/dde-calendar-at-cc-showpage.pid"

# dbus-monitor 输出示例：
#   method call time=... sender=:1.1 -> destination=org.deepin.dde.ControlCenter1 \
#       serial=2 path=/org/deepin/dde/ControlCenter1; \
#       interface=org.deepin.dde.ControlCenter1; member=ShowPage
#      string "system/langAndFormat"
_STRING_ARG_RE = re.compile(r'^\s+string "(.*)"\s*$')
_HEADER_RE = re.compile(r"^\S")


def _match_rule() -> str:
    return f"type='method_call',interface='{CC_INTERFACE}',member='{CC_METHOD}'"


def _fail(message: str, code: int = 1) -> int:
    print(f"FAIL: {message}", file=sys.stderr)
    return code


def _read_pidfile(path: Path) -> int | None:
    try:
        return int(path.read_text(encoding="utf-8").strip())
    except Exception:
        return None


def _stop_monitor(pidfile: Path) -> None:
    pid = _read_pidfile(pidfile)
    if pid is None:
        return
    for sig in (signal.SIGTERM, signal.SIGKILL):
        try:
            os.kill(pid, sig)
        except ProcessLookupError:
            break
        except OSError:
            break
        time.sleep(0.2)
    try:
        pidfile.unlink()
    except FileNotFoundError:
        pass


def parse_showpage_args(log_text: str) -> list[dict]:
    """从 dbus-monitor 日志中提取 ShowPage 调用及其字符串参数。

    返回 [{"arg": "...", "header": "..."}]（每个 ShowPage 调用一条）。
    """
    calls: list[dict] = []
    current: dict | None = None
    for raw in log_text.splitlines():
        line = raw.rstrip("\n")
        if "member=ShowPage" in line and "method call" in line:
            current = {"arg": None, "header": line.strip()}
            calls.append(current)
            continue
        if current is not None:
            match = _STRING_ARG_RE.match(line)
            if match:
                current["arg"] = match.group(1)
                current = None
                continue
            if _HEADER_RE.match(line):
                current = None
    return calls


def _read_cc_page() -> tuple[bool, str]:
    """读取 org.deepin.dde.ControlCenter1 的 Page 属性（只读）。"""
    dbus_send = shutil.which("dbus-send")
    if dbus_send:
        cmd = [
            dbus_send,
            "--session",
            "--print-reply",
            f"--dest={CC_BUS_NAME}",
            CC_OBJECT_PATH,
            "org.freedesktop.DBus.Properties.Get",
            f"string:{CC_INTERFACE}",
            f"string:{CC_PAGE_PROPERTY}",
        ]
        try:
            proc = subprocess.run(
                cmd, capture_output=True, text=True, timeout=10, check=False
            )
        except subprocess.TimeoutExpired:
            return False, "dbus-send timeout"
        if proc.returncode != 0:
            return False, (proc.stderr or proc.stdout or "dbus-send failed").strip()
        match = re.search(r'string "(.*)"', proc.stdout)
        if not match:
            return False, f"unexpected dbus-send output: {proc.stdout.strip()[:200]}"
        return True, match.group(1)

    gdbus = shutil.which("gdbus")
    if gdbus:
        cmd = [
            gdbus, "call", "--session",
            "--dest", CC_BUS_NAME,
            "--object-path", CC_OBJECT_PATH,
            "--method", "org.freedesktop.DBus.Properties.Get",
            CC_INTERFACE, CC_PAGE_PROPERTY,
        ]
        try:
            proc = subprocess.run(
                cmd, capture_output=True, text=True, timeout=10, check=False
            )
        except subprocess.TimeoutExpired:
            return False, "gdbus timeout"
        if proc.returncode != 0:
            return False, (proc.stderr or proc.stdout or "gdbus failed").strip()
        match = re.search(r"'([^']*)'", proc.stdout)
        if not match:
            return False, f"unexpected gdbus output: {proc.stdout.strip()[:200]}"
        return True, match.group(1)

    return False, "neither dbus-send nor gdbus is installed"


# ─── subcommands ────────────────────────────────────────────────────────


def cmd_monitor(args: argparse.Namespace) -> int:
    log = Path(args.log)
    pidfile = Path(args.pidfile)
    log.parent.mkdir(parents=True, exist_ok=True)
    for path in (log, Path(str(log) + ".err"), pidfile):
        try:
            path.unlink()
        except FileNotFoundError:
            pass

    monitor = shutil.which("dbus-monitor")
    if not monitor:
        return _fail("dbus-monitor not found; cannot capture ShowPage (local_gap)", 2)

    out_handle = open(log, "wb")
    err_handle = open(str(log) + ".err", "wb")
    proc = subprocess.Popen(
        [monitor, _match_rule()],
        stdin=subprocess.DEVNULL,
        stdout=out_handle,
        stderr=err_handle,
        start_new_session=True,
    )
    time.sleep(0.5)
    if proc.poll() is not None:
        tail = ""
        try:
            tail = Path(str(log) + ".err").read_text(encoding="utf-8", errors="ignore")[-400:]
        except OSError:
            pass
        return _fail(f"dbus-monitor exited early (rc={proc.returncode}): {tail}", 2)

    pidfile.write_text(str(proc.pid), encoding="utf-8")
    print(f"MONITOR_READY pid={proc.pid} log={log}")
    return 0


def cmd_verify(args: argparse.Namespace) -> int:
    log = Path(args.log)
    pidfile = Path(args.pidfile) if args.pidfile else None
    expects = [x.strip() for x in str(args.expect or "").split(",") if x.strip()]
    forbids = [x.strip() for x in str(args.forbid or "").split(",") if x.strip()]
    if not expects:
        return _fail("--expect is required", 2)

    deadline = time.monotonic() + max(0.0, float(args.timeout))
    last_seen: list[dict] = []
    try:
        while True:
            text = ""
            if log.is_file():
                text = log.read_text(encoding="utf-8", errors="ignore")
            calls = parse_showpage_args(text)
            last_seen = calls
            for call in calls:
                arg = call["arg"]
                if arg is None:
                    continue
                if arg in forbids:
                    return _fail(
                        f"ShowPage called with forbidden fallback path {arg!r} "
                        f"(expected {expects}); header={call['header'][:160]}"
                    )
                if arg in expects:
                    print(
                        f"PASS: ShowPage captured with expected path {arg!r} "
                        f"(calls={len(calls)})"
                    )
                    return 0
            if time.monotonic() >= deadline:
                break
            time.sleep(0.3)

        if not last_seen:
            return _fail(
                f"no ShowPage method_call observed within {args.timeout}s "
                f"(link unresponsive or click missed); log={log}"
            )
        seen = [c["arg"] for c in last_seen]
        return _fail(
            f"ShowPage called with unexpected path(s) {seen!r}; expected {expects!r}, "
            f"forbidden {forbids!r}"
        )
    finally:
        if pidfile is not None and args.stop_monitor:
            _stop_monitor(pidfile)


def cmd_check_page(args: argparse.Namespace) -> int:
    expect = str(args.expect or "").strip()
    if not expect:
        return _fail("--expect is required", 2)
    deadline = time.monotonic() + max(0.0, float(args.timeout))
    last = ""
    last_err = ""
    while True:
        ok, value = _read_cc_page()
        if ok:
            last = value
            if value == expect:
                print(f"PASS: ControlCenter1.{CC_PAGE_PROPERTY} == {value!r}")
                return 0
        else:
            last_err = value
        if time.monotonic() >= deadline:
            break
        time.sleep(0.5)

    if last_err and not last:
        return _fail(
            f"cannot read ControlCenter1.{CC_PAGE_PROPERTY} within {args.timeout}s: {last_err}"
        )
    return _fail(
        f"ControlCenter1.{CC_PAGE_PROPERTY} expected {expect!r}, got {last!r}"
    )


def cmd_stop(args: argparse.Namespace) -> int:
    pidfile = Path(args.pidfile)
    _stop_monitor(pidfile)
    print(f"STOPPED pidfile={pidfile}")
    return 0


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description=__doc__)
    sub = parser.add_subparsers(dest="command", required=True)

    p_mon = sub.add_parser("monitor", help="start dbus-monitor for ShowPage")
    p_mon.add_argument("--log", default=DEFAULT_LOG)
    p_mon.add_argument("--pidfile", default=DEFAULT_PIDFILE)
    p_mon.set_defaults(func=cmd_monitor)

    p_ver = sub.add_parser("verify", help="assert captured ShowPage argument")
    p_ver.add_argument("--log", default=DEFAULT_LOG)
    p_ver.add_argument("--pidfile", default=DEFAULT_PIDFILE)
    p_ver.add_argument("--expect", required=True)
    p_ver.add_argument("--forbid", default="")
    p_ver.add_argument("--timeout", type=float, default=10.0)
    p_ver.add_argument("--no-stop", dest="stop_monitor", action="store_false")
    p_ver.set_defaults(stop_monitor=True, func=cmd_verify)

    p_page = sub.add_parser("check-page", help="assert ControlCenter1.Page property")
    p_page.add_argument("--expect", required=True)
    p_page.add_argument("--timeout", type=float, default=15.0)
    p_page.set_defaults(func=cmd_check_page)

    p_stop = sub.add_parser("stop", help="stop monitor from pidfile")
    p_stop.add_argument("--pidfile", default=DEFAULT_PIDFILE)
    p_stop.set_defaults(func=cmd_stop)
    return parser


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    return int(args.func(args))


if __name__ == "__main__":
    sys.exit(main())
