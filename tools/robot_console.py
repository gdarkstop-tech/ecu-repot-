"""Interactive USB console for the robot (development, testing and first-time setup).

    python tools/robot_console.py                  # auto-detect the robot's port
    python tools/robot_console.py --port COM5
    python tools/robot_console.py provision        # guided Wi-Fi + gateway + token setup
    python tools/robot_console.py --sim firmware/sim/build/robot_sim

Console commands (anything starting with '{' is sent as raw JSON):
    face happy | state LISTENING | text Hello | show letter A | say Hi there | mute on|off
    status | ping | selftest | mic 3000 | tone 440 | loopback | wifi | ask <question> | config_get
    voice | voice preview <fahad|male|female> [ar|en] | voice set <male|female|name>
    read <text>        show text the way an answer is shown without a speaker
    set <key> <value>   (wifi_ssid, gateway_url, lang, child_age, volume, mic_gain, oled_driver, mic_channel,
                         speaker on|off, screen light|dark, voice male|female|<name>)
    secret <key>        (wifi_pass / device_token, typed hidden)
    distance            VL53L0X reading (state clear / obstacle / stale / fault)
    drive_auth on|off   authorize the SIMULATED motor outputs (no motor pin is driven by this firmware)
    drive <x> <y> [s]   hold the stick at x,y (-1..1) for s seconds (default 1), sent at 20 Hz
    estop | estop off   emergency stop / clear it
    action <name> [k=v ...]   e.g. action move_robot direction=forward ms=800 | action read_distance
    reboot | quit
"""
from __future__ import annotations

import argparse
import getpass
import json
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
from robotlink import Event, RobotLink, likely_esp32_ports  # noqa: E402

QUIET = {"pong"}


def show(ev: Event) -> None:
    d = ev.data
    if d is None:
        print(f"  ~ {ev.raw}")
        return
    if d.get("evt") == "ack" and d.get("ok"):
        return  # successful acks are noise in the console
    print(f"  < {json.dumps(d, ensure_ascii=False)}")


def connect(args) -> RobotLink:
    link = RobotLink(on_event=show)
    if args.sim:
        link.open_sim(args.sim)
        print(f"Connected to simulator {args.sim}")
        return link
    port = args.port
    if not port:
        cands = likely_esp32_ports()
        if not cands:
            sys.exit("No ESP32-S3 port found. Check the USB cable/driver, or pass --port.")
        port = cands[0].device
    link.open_serial(port)
    print(f"Connected to {port}. Type 'help' for commands.")
    return link


def provision(link: RobotLink) -> None:
    print("Robot provisioning. Values are stored in the robot's flash (NVS).")
    print("Secrets are typed hidden and are never printed by the robot.\n")
    ssid = input("Wi-Fi network name (2.4 GHz): ").strip()
    pw = getpass.getpass("Wi-Fi password (hidden): ")
    url = input("AI gateway URL (https://...): ").strip()
    token = getpass.getpass("Device token from 'python -m robot_gateway.devices add' (hidden): ").strip()
    lang = input("Language [auto/en/ar] (auto): ").strip() or "auto"
    age = input("Child's age [3-12] (6): ").strip() or "6"
    spk = input("Is the MAX98357A speaker installed? [y/N] (no = answers shown as text on the OLED): ")
    speaker = "on" if spk.strip().lower() in ("y", "yes") else "off"
    for key, value in [("wifi_ssid", ssid), ("wifi_pass", pw), ("gateway_url", url), ("device_token", token),
                       ("lang", lang), ("child_age", age), ("speaker", speaker)]:
        a = link.request("config", 3, key=key, value=value)
        status = "ok" if a and a.get("ok") else f"REJECTED ({a.get('err') if a else 'no answer'})"
        print(f"  {key}: {status}")
    link.request("reboot", 3)  # the speaker/output setting takes effect after a restart
    print("\nRestarting the robot to apply the settings...")
    time.sleep(6)
    print("Waiting for Wi-Fi...")
    for _ in range(15):
        link.send("status")
        st = link.wait_for(lambda d: d.get("evt") == "status", 3) or {}
        if st.get("wifi", {}).get("connected"):
            print(f"  Wi-Fi connected, IP {st['wifi'].get('ip')}, RSSI {st['wifi'].get('rssi')} dBm")
            break
        time.sleep(2)
    else:
        print("  Wi-Fi not connected yet — check the name/password (2.4 GHz only).")


def repl(link: RobotLink) -> None:
    aliases = {"mic": ("mic_test", "ms"), "tone": ("tone", "hz"), "wifi": ("wifi_scan", None)}
    while True:
        try:
            line = input("> ").strip()
        except (EOFError, KeyboardInterrupt):
            break
        if not line:
            continue
        if line in ("quit", "exit"):
            break
        if line == "help":
            print(__doc__)
            continue
        if line.startswith("{"):
            link.send_raw(line)
            continue
        cmd, _, rest = line.partition(" ")
        rest = rest.strip()
        if cmd == "face":
            link.send("face", expr=rest or "happy")
        elif cmd == "state":
            link.send("state", state=rest.upper())
        elif cmd == "text":
            link.send("text", text=rest)
        elif cmd == "say":
            link.send("say", text=rest)
        elif cmd == "show":
            kind, _, value = rest.partition(" ")
            link.send("show", kind=kind, value=value)
        elif cmd == "mute":
            link.send("mute", on=rest != "off")
        elif cmd == "ask":
            link.send("turn_text", text=rest)
        elif cmd == "voice":
            # voice                      -> list the voices
            # voice preview fahad [ar]   -> hear one before choosing
            # voice set male|female|name -> choose it (saved on the robot)
            sub, _, arg = rest.partition(" ")
            if sub == "preview" and arg:
                name, _, lang = arg.partition(" ")
                link.send("voice_preview", voice=name.lower(), **({"lang": lang.strip()} if lang.strip() else {}))
            elif sub == "set" and arg:
                link.send("config", key="voice", value=arg.strip().lower())
            else:
                print("  Arabic  male: fahad sultan abdullah   female: lulwa noura aisha")
                print("  English male: troy austin daniel       female: hannah autumn diana")
                print("  voice preview <name|male|female> [ar|en]   then   voice set <name|male|female>")
                continue
        elif cmd == "read":
            link.send("read", text=rest)
        elif cmd == "set":
            key, _, value = rest.partition(" ")
            link.send("config", key=key, value=value)
        elif cmd == "secret":
            link.send("config", key=rest, value=getpass.getpass(f"{rest} (hidden): "))
        elif cmd == "drive_auth":
            link.send("drive_auth", on=rest != "off")
        elif cmd == "estop":
            link.send("estop", on=rest != "off")
        elif cmd == "drive":
            parts = rest.split()
            try:
                x, y = float(parts[0]), float(parts[1])
                secs = float(parts[2]) if len(parts) > 2 else 1.0
            except (IndexError, ValueError):
                print("  usage: drive <x> <y> [seconds]")
                continue
            end = time.monotonic() + min(secs, 10.0)
            while time.monotonic() < end:  # like a controller: a fresh command every 50 ms
                link.send("drive", x=x, y=y)
                time.sleep(0.05)
            link.send("drive", x=0, y=0)
        elif cmd == "action":
            name, *pairs = rest.split()
            params: dict = {"name": name}
            for kv in pairs:
                k, _, v = kv.partition("=")
                params[k] = int(v) if v.lstrip("-").isdigit() else v
            link.send("action", **params)
        elif cmd == "loopback":
            print("  speak after the beep...")
            link.send("loopback", ms=3000)
        elif cmd in aliases:
            name, param = aliases[cmd]
            if param and rest.isdigit():
                link.send(name, **{param: int(rest)})
            else:
                link.send(name)
        else:
            link.send(cmd)
        time.sleep(0.15)


def main() -> None:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("action", nargs="?", choices=["console", "provision"], default="console")
    ap.add_argument("--port")
    ap.add_argument("--sim")
    args = ap.parse_args()
    link = connect(args)
    try:
        if args.action == "provision":
            link.on_event = None
            provision(link)
        else:
            repl(link)
    finally:
        link.close()


if __name__ == "__main__":
    main()
