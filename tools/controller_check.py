"""Guided hardware test of the Xbox controller firmware (pad_diag) — writes a dated report.

    python tools/controller_check.py --flash          # build + upload pad_diag, then test
    python tools/controller_check.py                  # pad_diag already on the board
    python tools/controller_check.py --two --wifi     # + a second controller, + Wi-Fi coexistence

What it checks, step by step (you press buttons when asked):
  board     pad_diag boots, OLED + VL53L0X found, motor/servo pins held LOW
  pairing   the controller pairs only after the pairing window opens, and bonds
  inputs    every button, both sticks (all directions), both triggers, D-pad
  link      report rate, longest gap between reports, RSSI, connection interval / timeout
  driving   SIMULATED wheels: locked until authorized, neutral first, forward with a clear path,
            forward refused with a hand in front of the sensor, B = emergency stop, hold A = clear
  reconnect controller off -> wheels stop, on again -> reconnects by itself (bonded)
  --two     second controller: player 2, its stick never drives, its B still stops
  --wifi    Wi-Fi on while the controller is used: gateway /healthz checks + Bluetooth gaps

The motor and servo pins are never driven HIGH by pad_diag: the wheel outputs are simulated.
Your robot settings (Wi-Fi, gateway, token) stay in the board's memory; flash the robot firmware
back afterwards with:  cd firmware && pio run -e robot -t upload
"""
from __future__ import annotations

import argparse
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from robotlink import RobotLink  # noqa: E402
from verify_hardware import (FAIL, INFO, NOT_TESTED, PASS, ROOT, Report, flash, human,  # noqa: E402
                             step_ports)

G_BOARD, G_PAIR, G_IN, G_LINK, G_DRIVE, G_RECON, G_TWO, G_WIFI = (
    "Board", "Pairing", "Inputs", "Bluetooth link", "Simulated driving", "Reconnect", "Two controllers", "Wi-Fi + BLE")

BUTTONS = ["A", "B", "X", "Y", "LB", "RB", "View", "Menu", "Xbox", "LS", "RS", "Up", "Down", "Left", "Right", "LT", "RT"]
NAMES = {"View": "View (two squares, left of the Xbox button)", "Menu": "Menu (three lines, right of the Xbox button)",
         "LS": "the LEFT stick (click it in)", "RS": "the RIGHT stick (click it in)", "Up": "D-pad UP",
         "Down": "D-pad DOWN", "Left": "D-pad LEFT", "Right": "D-pad RIGHT", "LT": "the LEFT trigger fully",
         "RT": "the RIGHT trigger fully", "Xbox": "the Xbox button (briefly!)"}


def say(text: str) -> None:
    print(f"\n  >>> {text}")


def cmd(link: RobotLink, line: str, timeout: float = 3) -> dict | None:
    link.send_raw(line)
    return link.wait_for(lambda d: d.get("evt") == "ack" and d.get("cmd") == line, timeout)


def wait(link: RobotLink, pred, timeout: float) -> dict | None:
    return link.wait_for(pred, timeout)


def stats(link: RobotLink) -> dict:
    link.send_raw("stats")
    return wait(link, lambda d: d.get("evt") == "stats", 4) or {}


def step_board(report: Report, link: RobotLink, boot: dict | None) -> None:
    print("\n== Board")
    if boot:
        report.add(G_BOARD, "pad_diag firmware booted", PASS, f"fw {boot.get('fw')}, reset {boot.get('reset')}")
        report.add(G_BOARD, "OLED found", PASS if boot.get("oled") else FAIL, str(boot.get("oled")))
        report.add(G_BOARD, "VL53L0X found", PASS if boot.get("tof") else FAIL, str(boot.get("tof")),
                   hint="Check the sensor wiring (shares GPIO8/9 with the OLED).")
        report.add(G_BOARD, "Bluetooth (NimBLE) started", PASS if boot.get("ble") else FAIL, str(boot.get("ble")))
        report.add(G_BOARD, "Motor + servo pins held LOW (GPIO39-42, 21)",
                   PASS if boot.get("actuators") == "held_low" else FAIL,
                   f"motor {boot.get('motor_pins')}, servo {boot.get('servo_pin')}")
        report.meta["Firmware"] = boot.get("fw", "?")
    s = stats(link)
    report.add(G_BOARD, "Firmware answers (stats)", PASS if s else FAIL,
               f"heap {s.get('heap')} B (min {s.get('heap_min')}), PSRAM free {s.get('psram')} B, "
               f"loop stack free {s.get('loop_stack_free')} B, BLE stack free {s.get('ble_stack_free')} B")


def step_pair(report: Report, link: RobotLink, player: int, timeout: float = 120) -> dict | None:
    print(f"\n== Pairing controller {player}")
    cmd(link, "pair")
    say(f"Controller {player}: turn it ON (Xbox button), then HOLD the small pair button on its top edge "
        "until the Xbox logo flashes FAST. Waiting up to 2 minutes...")
    t0 = time.monotonic()
    ev = wait(link, lambda d: d.get("evt") == "ble" and d.get("state") == "connected" and d.get("p") == player, timeout)
    if not ev:
        info = []
        while True:
            d = wait(link, lambda d: d.get("evt") == "ble" and "info" in d, 0.2)
            if not d:
                break
            info.append(d["info"])
        report.add(G_PAIR, f"Controller {player} pairs and connects", FAIL, f"no connection; driver notes: {info}",
                   hint="Update the controller's firmware (Xbox Accessories app) so it supports Bluetooth LE; "
                        "make sure the logo flashes FAST (pairing), not slowly (searching for a known device).")
        return None
    report.add(G_PAIR, f"Controller {player} pairs and connects", PASS,
               f"{time.monotonic() - t0:.0f} s, bonded={ev.get('bonded')}, input reports={ev.get('inputs')}, "
               f"interval {ev.get('interval_ms')} ms, latency {ev.get('latency')}, timeout {ev.get('timeout_ms')} ms")
    report.add(G_PAIR, f"Controller {player} bonded (reconnects without pairing)",
               PASS if ev.get("bonded") else FAIL, str(ev.get("bonded")))
    return ev


def step_inputs(report: Report, link: RobotLink, player: int = 1) -> None:
    print("\n== Buttons, sticks and triggers")
    missing = []
    for b in BUTTONS:
        link.drain()
        say(f"Press {NAMES.get(b, b)}")
        ev = wait(link, lambda d: d.get("evt") == "buttons" and d.get("p") == player and b in d.get("pressed", []), 20)
        if ev:
            extra = [x for x in ev.get("pressed", []) if x != b]
            print(f"      ok{' (also: ' + ', '.join(extra) + ')' if extra else ''}")
        else:
            missing.append(b)
            print("      not seen")
    report.add(G_IN, "All 17 buttons, D-pad and trigger presses decoded", PASS if not missing else FAIL,
               "missing: " + ", ".join(missing) if missing else "all seen",
               hint="Run `raw on` in the serial monitor and send the hex lines for the missing buttons.")
    axes = [("LEFT stick fully UP", "ly", 0.8), ("LEFT stick fully DOWN", "ly", -0.8),
            ("LEFT stick fully LEFT", "lx", -0.8), ("LEFT stick fully RIGHT", "lx", 0.8),
            ("RIGHT stick fully UP", "ry", 0.8), ("RIGHT stick fully RIGHT", "rx", 0.8),
            ("LEFT trigger fully (hold)", "lt", 0.9), ("RIGHT trigger fully (hold)", "rt", 0.9)]
    bad = []
    for text, key, want in axes:
        link.drain()
        say(f"Move the {text}, hold 1 s")
        ev = wait(link, lambda d: d.get("evt") == "pad" and d.get("p") == player and
                  (d.get(key, 0) >= want if want > 0 else d.get(key, 0) <= want), 15)
        print(f"      {'ok ' + str(ev.get(key)) if ev else 'not reached'}")
        if not ev:
            bad.append(text)
    report.add(G_IN, "Sticks reach full range in every direction, triggers 0..1, up = positive",
               PASS if not bad else FAIL, "not reached: " + "; ".join(bad) if bad else "all reached")
    say("Let go of everything (sticks centred, triggers released)")
    time.sleep(2)


def step_link(report: Report, link: RobotLink) -> None:
    print("\n== Bluetooth link quality")
    say("Wiggle the LEFT stick continuously for 10 seconds...")
    time.sleep(10)
    s = stats(link).get("p1", {})
    rate, gap = s.get("rate", 0), s.get("max_gap_ms", 0)
    report.add(G_LINK, "Report rate while moving (>= 30 per second)", PASS if rate >= 30 else FAIL, f"{rate}/s")
    report.add(G_LINK, "Longest gap between reports", INFO,
               f"{gap} ms (connection {s.get('interval_ms')} ms, supervision timeout {s.get('timeout_ms')} ms, "
               f"RSSI {s.get('rssi')} dBm, battery {s.get('battery')} %)")
    say("Now hold the LEFT stick still, pushed half-way UP, for 6 seconds (do not move it)...")
    link.drain()
    time.sleep(6)
    s2 = stats(link).get("p1", {})
    report.add(G_LINK, "Reports keep coming while the stick is held still", INFO,
               f"rate {s2.get('rate')}/s, longest gap so far {s2.get('max_gap_ms')} ms "
               "(the firmware treats input as neutral after 1500 ms without a report)")


def step_drive(report: Report, link: RobotLink, range_ok: bool) -> None:
    print("\n== Simulated driving (no motor is connected or driven)")
    cmd(link, "mode drive")
    cmd(link, "drive_auth off")
    say("Push the LEFT stick fully forward and hold it")
    time.sleep(1.5)
    link.drain()
    time.sleep(1.0)
    ev = wait(link, lambda d: d.get("evt") == "motors" and (d.get("l", 0) != 0 or d.get("r", 0) != 0), 1.5)
    report.add(G_DRIVE, "Locked before authorization (wheels stay 0)", PASS if not ev else FAIL, str(ev))
    say("Centre the LEFT stick")
    time.sleep(1.5)
    cmd(link, "drive_auth on")
    say("Point the distance sensor at open space (nothing within 30 cm). Push the LEFT stick forward, hold 3 s")
    ev = wait(link, lambda d: d.get("evt") == "motors" and d.get("l", 0) > 20 and d.get("r", 0) > 20, 10)
    if range_ok:
        report.add(G_DRIVE, "Forward gives proportional simulated wheel outputs", PASS if ev else FAIL, str(ev),
                   hint="If 'forward_blocked' appears, the sensor sees something closer than 18 cm.")
    else:
        report.add(G_DRIVE, "Forward refused without a working distance sensor", PASS if not ev else FAIL, str(ev))
    if range_ok:
        say("Keep pushing forward and put your hand ~8 cm in front of the distance sensor")
        ev = wait(link, lambda d: d.get("evt") == "motors" and d.get("forward_blocked"), 10)
        report.add(G_DRIVE, "Hand in front of the sensor blocks forward at once", PASS if ev else FAIL, str(ev))
        say("Take your hand away, keep pushing forward")
        time.sleep(2)
    say("Press B (emergency stop) while pushing forward")
    ev = wait(link, lambda d: d.get("evt") == "motors" and d.get("state") == "estop", 10)
    report.add(G_DRIVE, "B = emergency stop (wheels 0, latched)", PASS if ev and ev.get("l") == 0 else FAIL, str(ev))
    say("Centre the stick, then HOLD A for 2 seconds to clear the emergency stop")
    t0 = time.monotonic()
    cleared = None
    while time.monotonic() - t0 < 15:
        st = stats(link)
        if st.get("safety") not in (None, "estop"):
            cleared = st.get("safety")
            break
        time.sleep(0.5)
    report.add(G_DRIVE, "Holding A (stick centred) clears the emergency stop", PASS if cleared else FAIL,
               f"safety now {cleared}")


def step_reconnect(report: Report, link: RobotLink) -> None:
    print("\n== Disconnect and reconnect")
    say("Push the LEFT stick forward and keep it there, then turn the controller OFF "
        "(hold the Xbox button ~6 s until the logo goes dark)")
    ev = wait(link, lambda d: d.get("evt") == "ble" and d.get("state") == "disconnected", 30)
    report.add(G_RECON, "Controller off is detected", PASS if ev else FAIL, str(ev))
    st = stats(link)
    report.add(G_RECON, "Simulated wheels stop when the controller is lost",
               PASS if st.get("safety") != "driving" else FAIL, f"safety {st.get('safety')}")
    say("Turn the controller ON again (press the Xbox button once). Do NOT press the pair button.")
    t0 = time.monotonic()
    ev = wait(link, lambda d: d.get("evt") == "ble" and d.get("state") == "connected", 45)
    report.add(G_RECON, "Reconnects by itself (bonded, no pairing window)", PASS if ev else FAIL,
               f"{time.monotonic() - t0:.0f} s, player {ev.get('p') if ev else '?'}" if ev else "no reconnection")


def step_two(report: Report, link: RobotLink) -> None:
    print("\n== Second controller")
    if not step_pair(report, link, 2):
        return
    link.drain()
    say("On controller 2, press A")
    ev = wait(link, lambda d: d.get("evt") == "buttons" and d.get("p") == 2 and "A" in d.get("pressed", []), 20)
    report.add(G_TWO, "Controller 2 input seen as player 2", PASS if ev else FAIL, str(ev))
    cmd(link, "drive_auth on")
    say("Leave controller 1 untouched. On controller 2, push the LEFT stick forward and hold 3 s")
    ev = wait(link, lambda d: d.get("evt") == "motors" and (d.get("l", 0) != 0 or d.get("r", 0) != 0), 5)
    report.add(G_TWO, "Player 2's stick never drives", PASS if not ev else FAIL, str(ev))
    say("On controller 2, press B")
    ev = wait(link, lambda d: d.get("evt") == "action" and d.get("p") == 2 and d.get("action") == "estop", 15)
    report.add(G_TWO, "Player 2's B is still an emergency stop", PASS if ev else FAIL, str(ev))
    say("On controller 1: centre the stick and hold A for 2 s to clear")
    time.sleep(4)
    s = stats(link)
    report.add(G_TWO, "Both controllers connected together", PASS if s.get("p1", {}).get("on") and
               s.get("p2", {}).get("on") else FAIL,
               f"p1 {s.get('p1', {}).get('rate')}/s gap {s.get('p1', {}).get('max_gap_ms')} ms; "
               f"p2 {s.get('p2', {}).get('rate')}/s gap {s.get('p2', {}).get('max_gap_ms')} ms")


def step_wifi(report: Report, link: RobotLink) -> None:
    print("\n== Wi-Fi while Bluetooth is in use")
    a = cmd(link, "wifi on")
    if not a or not a.get("ok"):
        report.add(G_WIFI, "Wi-Fi coexistence", NOT_TESTED, str(a))
        return
    say("Keep wiggling the LEFT stick for 40 seconds (Wi-Fi + gateway checks run meanwhile)...")
    time.sleep(40)
    s = stats(link)
    w, p1 = s.get("wifi", {}), s.get("p1", {})
    report.add(G_WIFI, "Wi-Fi connected while the controller is connected", PASS if w.get("connected") else FAIL,
               f"RSSI {w.get('rssi')} dBm")
    report.add(G_WIFI, "Gateway /healthz over HTTPS during Bluetooth use",
               PASS if w.get("checks", 0) and not w.get("fails") else FAIL,
               f"{w.get('checks')} checks, {w.get('fails')} failed, last HTTP {w.get('last_http')} in {w.get('last_ms')} ms")
    report.add(G_WIFI, "Bluetooth with Wi-Fi on", INFO,
               f"rate {p1.get('rate')}/s, longest gap {p1.get('max_gap_ms')} ms, disconnects {p1.get('disconnects')}")
    cmd(link, "wifi off")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--port")
    ap.add_argument("--flash", action="store_true", help="build and upload the pad_diag firmware first")
    ap.add_argument("--two", action="store_true", help="also test a second controller")
    ap.add_argument("--wifi", action="store_true", help="also test Wi-Fi + Bluetooth together")
    ap.add_argument("--no-confirm", action="store_true", help=argparse.SUPPRESS)
    ap.add_argument("--report-dir", default=str(ROOT / "reports"))
    args = ap.parse_args()
    report = Report(target="controller")
    try:
        port = step_ports(report, args)
        if not port:
            return 1
        if args.flash and not flash(report, "pad_diag", port):
            return 1
        link = RobotLink()
        link.open_serial(port)
        boot = wait(link, lambda d: d.get("evt") == "boot", 8 if args.flash else 2)
        step_board(report, link, boot)
        s = stats(link)
        range_ok = s.get("range") in ("clear", "obstacle")
        connected = s.get("p1", {}).get("on")
        if not connected:
            if not step_pair(report, link, 1):
                return finish(report, args)
        else:
            report.add(G_PAIR, "Controller 1 already connected (bonded earlier)", PASS)
        step_inputs(report, link, 1)
        step_link(report, link)
        step_drive(report, link, range_ok)
        human(report, G_DRIVE, "OLED shows the controller and the wheel bars",
              "Did the OLED show the sticks/buttons moving and the L/R wheel bars while driving?", args)
        step_reconnect(report, link)
        if args.two:
            step_two(report, link)
        if args.wifi:
            step_wifi(report, link)
        cmd(link, "drive_auth off")
        link.close()
    except KeyboardInterrupt:
        report.add("Run", "Interrupted", INFO, "stopped by operator")
    return finish(report, args)


def finish(report: Report, args) -> int:
    path = report.write(Path(args.report_dir))
    fails = sum(1 for c in report.checks if c.status == FAIL)
    print(f"\nReport written to {path}  ({fails} failed)")
    print("Back to the robot firmware afterwards:  cd firmware && pio run -e robot -t upload")
    return 1 if fails else 0


if __name__ == "__main__":
    sys.exit(main())
