"""Breadboard-style wiring pictures for BMO (one per part), drawn from the V19 pin list.
Output: real/*.svg  (rendered to PNG by export_real.js)."""
import math, os

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "real")
os.makedirs(OUT, exist_ok=True)
FONT = "Red Hat Text, Arial, Helvetica, sans-serif"
W, H = 1600, 1100
P, BW, BH = 34, 70 * 2 + 21 * 34, 240
TOP = ['GND', 'TX', 'RX', '1', '2', '42', '41', '40', '39', '38', '37', '36', '35', '0', '45', '48', '47', '21', '20', '19', 'GND', 'GND']
BOT = ['3V3', '3V3', 'RST', '4', '5', '6', '7', '15', '16', '17', '18', '8', '3', '46', '9', '10', '11', '12', '13', '14', '5V', 'GND']
C = dict(red='#e53935', black='#263238', orange='#fb8c00', yellow='#fdd835', green='#43a047', blue='#1e88e5',
         purple='#8e24aa', brown='#8d6e63', white='#eceff1', grey='#90a4ae', cyan='#00acc1', pink='#ec407a', lime='#c0ca33')


def esc(s):
    return s.replace('&', '&amp;').replace('<', '&lt;').replace('>', '&gt;')


def text(x, y, s, size=14, fill='#263238', anchor='start', weight=400, extra=''):
    return (f'<text x="{x:.1f}" y="{y:.1f}" font-size="{size}" fill="{fill}" text-anchor="{anchor}" '
            f'font-weight="{weight}" {extra}>{esc(s)}</text>')


def rpath(pts, r=22):
    d = f'M{pts[0][0]:.1f} {pts[0][1]:.1f}'
    for i in range(1, len(pts) - 1):
        (x0, y0), (x1, y1), (x2, y2) = pts[i - 1], pts[i], pts[i + 1]
        v1, v2 = (x1 - x0, y1 - y0), (x2 - x1, y2 - y1)
        l1, l2 = math.hypot(*v1) or 1, math.hypot(*v2) or 1
        rr = min(r, l1 / 2, l2 / 2)
        a = (x1 - v1[0] / l1 * rr, y1 - v1[1] / l1 * rr)
        b = (x1 + v2[0] / l2 * rr, y1 + v2[1] / l2 * rr)
        d += f' L{a[0]:.1f} {a[1]:.1f} Q{x1:.1f} {y1:.1f} {b[0]:.1f} {b[1]:.1f}'
    return d + f' L{pts[-1][0]:.1f} {pts[-1][1]:.1f}'


def bez(a, b):
    (x1, y1, d1), (x2, y2, d2) = a, b
    k = max(60, abs(y2 - y1) * 0.55)
    s1 = -1 if d1 == 'up' else 1
    s2 = -1 if d2 == 'up' else 1
    return f'M{x1:.1f} {y1:.1f} C{x1:.1f} {y1 + s1 * k:.1f} {x2:.1f} {y2 + s2 * k:.1f} {x2:.1f} {y2:.1f}'


def wire(d, color):
    return (f'<path d="{d}" fill="none" stroke="#00000055" stroke-width="10" stroke-linecap="round" stroke-linejoin="round"/>'
            f'<path d="{d}" fill="none" stroke="{color}" stroke-width="7" stroke-linecap="round" stroke-linejoin="round"/>'
            f'<path d="{d}" fill="none" stroke="#ffffff" stroke-opacity=".35" stroke-width="2" stroke-linecap="round" '
            f'stroke-linejoin="round" transform="translate(-1.5,-1.5)"/>')


def housing(x, y, direction):
    """Dupont plug on a pin at (x, y); returns (svg, wire end)."""
    if direction == 'up':
        return (f'<rect x="{x - 7}" y="{y - 30}" width="14" height="26" rx="2" fill="#1c1f22"/>'
                f'<rect x="{x - 5}" y="{y - 28}" width="3" height="22" fill="#ffffff" opacity=".18"/>', (x, y - 30, 'up'))
    return (f'<rect x="{x - 7}" y="{y + 4}" width="14" height="26" rx="2" fill="#1c1f22"/>'
            f'<rect x="{x - 5}" y="{y + 6}" width="3" height="22" fill="#ffffff" opacity=".18"/>', (x, y + 30, 'down'))


# ------------------------------------------------------------------ ESP32-S3-DevKitC-1 (top view, USB to the right)
class Board:
    def __init__(s, x, y):
        s.x, s.y = x, y

    def pin(s, row, idx):
        px = s.x + 70 + idx * P
        return (px, s.y + 26) if row == 'T' else (px, s.y + BH - 26)

    def svg(s, used):
        x, y = s.x, s.y
        o = [f'<rect x="{x + 4}" y="{y + 8}" width="{BW}" height="{BH}" rx="14" fill="#00000030"/>',
             f'<rect x="{x}" y="{y}" width="{BW}" height="{BH}" rx="14" fill="#1f2a30" stroke="#3b4a52" stroke-width="2"/>']
        # module + antenna
        o += [f'<rect x="{x + 22}" y="{y + 60}" width="430" height="122" rx="6" fill="#16202a"/>',
              f'<path d="M{x + 34} {y + 76} h40 v14 h-30 v14 h30 v14 h-30 v14 h30 v14 h-30 v14 h40" fill="none" stroke="#c9a54a" stroke-width="3"/>',
              f'<rect x="{x + 110}" y="{y + 66}" width="336" height="110" rx="4" fill="#c7cfd4" stroke="#9aa6ad" stroke-width="2"/>',
              f'<rect x="{x + 118}" y="{y + 74}" width="320" height="94" rx="3" fill="none" stroke="#aeb8be" stroke-width="1.5"/>',
              text(x + 278, y + 116, 'ESP32-S3-WROOM-1', 18, '#37474f', 'middle', 700),
              text(x + 278, y + 140, 'N16R8 · 16 MB flash · 8 MB PSRAM', 13, '#455a64', 'middle')]
        # small parts
        o += [f'<rect x="{x + 540}" y="{y + 98}" width="44" height="44" rx="3" fill="#111"/>',
              f'<rect x="{x + 712}" y="{y + 84}" width="34" height="26" rx="4" fill="#d9d9d9"/><circle cx="{x + 729}" cy="{y + 97}" r="8" fill="#555"/>',
              f'<rect x="{x + 712}" y="{y + 132}" width="34" height="26" rx="4" fill="#d9d9d9"/><circle cx="{x + 729}" cy="{y + 145}" r="8" fill="#555"/>',
              text(x + 704, y + 102, 'BOOT', 11, '#cfd8dc', 'end'), text(x + 704, y + 150, 'RST', 11, '#cfd8dc', 'end')]
        for k, yy in enumerate((y + 66, y + 146)):  # two USB-C ports
            o += [f'<rect x="{x + BW - 34}" y="{yy}" width="50" height="30" rx="9" fill="#b0bec5" stroke="#78909c" stroke-width="2"/>',
                  f'<rect x="{x + BW - 22}" y="{yy + 10}" width="30" height="10" rx="5" fill="#455a64"/>']
        o.append(text(x + BW - 9, y + 128, 'USB-C', 12, '#cfd8dc', 'middle'))
        # headers
        for row, names in (('T', TOP), ('B', BOT)):
            hy = y + 26 if row == 'T' else y + BH - 26
            o.append(f'<rect x="{x + 52}" y="{hy - 14}" width="{21 * P + 36}" height="28" rx="3" fill="#0d0f10"/>')
            for i, n in enumerate(names):
                px, py = s.pin(row, i)
                col = used.get((row, i))
                o.append(f'<rect x="{px - 5}" y="{py - 5}" width="10" height="10" fill="#d4af37"/>')
                ly = y + 60 if row == 'T' else y + BH - 50
                if col:
                    o.append(f'<rect x="{px - 16}" y="{ly - 15}" width="32" height="20" rx="5" fill="{col}"/>')
                    o.append(text(px, ly, n, 13, '#ffffff' if col not in (C['yellow'], C['white'], C['lime']) else '#111',
                                  'middle', 800))
                else:
                    o.append(text(px, ly, n, 12, '#8fa3ad', 'middle'))
        o += [text(x + 40, y + 30, 'J3', 12, '#cfd8dc', 'middle', 700), text(x + 40, y + BH - 22, 'J1', 12, '#cfd8dc', 'middle', 700),
              text(x + 40, y - 8, 'pin 1 ›', 12, '#546e7a', 'middle'), text(x + 40, y + BH + 20, 'pin 1 ›', 12, '#546e7a', 'middle')]
        return ''.join(o)


# ------------------------------------------------------------------ parts
def header_row(x0, y, names, pitch, labels_below, color='#ffffff', size=12, vertical=False):
    """A row of pins with silkscreen names; returns (svg, {name: (x, y)})."""
    o, pos = [f'<rect x="{x0 - pitch / 2}" y="{y - 11}" width="{pitch * len(names)}" height="22" rx="3" fill="#0d0f10"/>'], {}
    for i, n in enumerate(names):
        px = x0 + i * pitch
        o.append(f'<rect x="{px - 4.5}" y="{y - 4.5}" width="9" height="9" fill="#d4af37"/>')
        if vertical:
            ly = y + 18 if labels_below else y - 18
            anchor = 'end' if labels_below else 'start'
            o.append(f'<text x="{px + 4}" y="{ly}" font-size="{size}" fill="{color}" font-weight="700" text-anchor="{anchor}" '
                     f'transform="rotate(-90 {px + 4} {ly})">{esc(n)}</text>')
        else:
            o.append(text(px, y + (24 if labels_below else -16), n, size, color, 'middle', 700))
        pos[n] = (px, y)
    return ''.join(o), pos


def screen(x, y):
    w, h = 300, 440
    names = ['VCC', 'GND', 'CS', 'RESET', 'DC/RS', 'SDI(MOSI)', 'SCK', 'LED', 'SDO(MISO)', 'T_CLK', 'T_CS', 'T_DIN', 'T_DO', 'T_IRQ']
    o = [f'<rect x="{x + 4}" y="{y + 8}" width="{w}" height="{h}" rx="10" fill="#00000030"/>',
         f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#c62828" stroke="#8e1b1b" stroke-width="2"/>']
    for cx, cy in ((x + 14, y + 14), (x + w - 14, y + 14), (x + 14, y + h - 14), (x + w - 14, y + h - 14)):
        o.append(f'<circle cx="{cx}" cy="{cy}" r="6" fill="#f5f5f5" stroke="#8e1b1b"/>')
    o += [f'<rect x="{x + 26}" y="{y + 26}" width="{w - 52}" height="{h - 150}" rx="6" fill="#101418"/>',
          f'<rect x="{x + 36}" y="{y + 36}" width="{w - 72}" height="{h - 170}" fill="#6ed7a7"/>']
    cx, cy = x + w / 2, y + 36 + (h - 170) / 2
    o += [f'<rect x="{cx - 52}" y="{cy - 40}" width="22" height="46" rx="11" fill="#14262a"/>',
          f'<rect x="{cx + 30}" y="{cy - 40}" width="22" height="46" rx="11" fill="#14262a"/>',
          f'<path d="M{cx - 30} {cy + 30} Q{cx} {cy + 56} {cx + 30} {cy + 30}" fill="none" stroke="#14262a" stroke-width="7" stroke-linecap="round"/>',
          text(cx, y + h - 102, '3.5" TFT SPI 480×320', 14, '#ffffff', 'middle', 700),
          text(cx, y + h - 84, 'ILI9488', 13, '#ffcdd2', 'middle')]
    hs, pos = header_row(x + 20, y + h - 16, names, 20, False, '#ffffff', 11, vertical=True)
    o.append(hs)
    return ''.join(o), {k: (a, b, 'down') for k, (a, b) in pos.items()}


def inmp441(cx, cy):
    names = ['SCK', 'WS', 'L/R', 'SD', 'VDD', 'GND']
    o = [f'<circle cx="{cx + 4}" cy="{cy + 6}" r="100" fill="#00000030"/>', f'<circle cx="{cx}" cy="{cy}" r="100" fill="#1565c0" stroke="#0d47a1" stroke-width="2"/>',
         f'<circle cx="{cx}" cy="{cy + 32}" r="24" fill="#cfd8dc" stroke="#90a4ae" stroke-width="2"/>', f'<circle cx="{cx}" cy="{cy + 32}" r="5" fill="#37474f"/>',
         text(cx, cy + 80, 'INMP441', 15, '#ffffff', 'middle', 700)]
    hs, pos = header_row(cx - 70, cy - 54, names, 28, True, '#ffffff', 11)
    o.append(hs)
    return ''.join(o), {k: (a, b, 'up') for k, (a, b) in pos.items()}


def max98357(x, y):
    w, h = 200, 170
    names = ['LRC', 'BCLK', 'DIN', 'GAIN', 'SD', 'GND', 'Vin']
    o = [f'<rect x="{x + 4}" y="{y + 7}" width="{w}" height="{h}" rx="10" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#6a1b9a" stroke="#4a148c" stroke-width="2"/>',
         f'<rect x="{x + 70}" y="{y + 78}" width="60" height="34" rx="3" fill="#111"/>', text(x + w / 2, y + 128, 'MAX98357A', 14, '#ffffff', 'middle', 700),
         f'<rect x="{x + 50}" y="{y + h - 28}" width="100" height="34" rx="4" fill="#2e7d32" stroke="#1b5e20"/>',
         f'<circle cx="{x + 75}" cy="{y + h - 11}" r="9" fill="#cfd8dc"/><path d="M{x + 69} {y + h - 11}h12" stroke="#455a64" stroke-width="2"/>',
         f'<circle cx="{x + 125}" cy="{y + h - 11}" r="9" fill="#cfd8dc"/><path d="M{x + 119} {y + h - 11}h12" stroke="#455a64" stroke-width="2"/>',
         text(x + 52, y + h - 34, '+', 15, '#ffffff', 'middle', 800), text(x + 148, y + h - 34, '−', 15, '#ffffff', 'middle', 800)]
    hs, pos = header_row(x + 28, y + 22, names, 24, True, '#ffffff', 11, vertical=True)
    o.append(hs)
    pins = {k: (a, b, 'up') for k, (a, b) in pos.items()}
    pins['SPK+'] = (x + 75, y + h + 6, 'down')
    pins['SPK-'] = (x + 125, y + h + 6, 'down')
    return ''.join(o), pins


def speaker(cx, cy):
    return (f'<circle cx="{cx + 4}" cy="{cy + 6}" r="70" fill="#00000030"/><circle cx="{cx}" cy="{cy}" r="70" fill="#37474f" stroke="#263238" stroke-width="3"/>'
            f'<circle cx="{cx}" cy="{cy}" r="52" fill="#263238"/><circle cx="{cx}" cy="{cy}" r="20" fill="#546e7a"/>'
            + text(cx, cy + 96, 'speaker 4 Ω 3 W', 14, '#263238', 'middle', 700))


def vl53l0x(x, y):
    w, h = 210, 140
    names = ['VIN', 'GND', 'SCL', 'SDA', 'GPIO1', 'XSHUT']
    o = [f'<rect x="{x + 4}" y="{y + 7}" width="{w}" height="{h}" rx="10" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#4527a0" stroke="#311b92" stroke-width="2"/>',
         f'<rect x="{x + 79}" y="{y + 84}" width="52" height="28" rx="4" fill="#111"/>', f'<circle cx="{x + 93}" cy="{y + 98}" r="7" fill="#7e57c2"/><circle cx="{x + 117}" cy="{y + 98}" r="7" fill="#7e57c2"/>',
         text(x + w / 2, y + 130, 'VL53L0X (laser)', 13, '#ffffff', 'middle', 700)]
    hs, pos = header_row(x + 30, y + 20, names, 30, True, '#ffffff', 11, vertical=True)
    o.append(hs)
    return ''.join(o), {k: (a, b, 'up') for k, (a, b) in pos.items()}


def push_button(cx, cy, cap, name):
    o = [f'<circle cx="{cx + 3}" cy="{cy + 6}" r="44" fill="#00000030"/>', f'<circle cx="{cx}" cy="{cy}" r="44" fill="#b0bec5" stroke="#78909c" stroke-width="3"/>',
         f'<circle cx="{cx}" cy="{cy}" r="30" fill="{cap}" stroke="#00000040" stroke-width="3"/>', f'<circle cx="{cx - 9}" cy="{cy - 10}" r="9" fill="#ffffff" opacity=".35"/>',
         f'<rect x="{cx - 24}" y="{cy - 64}" width="10" height="22" fill="#cfd8dc" stroke="#90a4ae"/>', f'<rect x="{cx + 14}" y="{cy - 64}" width="10" height="22" fill="#cfd8dc" stroke="#90a4ae"/>',
         text(cx, cy + 70, name, 16, '#263238', 'middle', 800)]
    return ''.join(o), {'A': (cx - 19, cy - 64, 'up'), 'B': (cx + 19, cy - 64, 'up')}


def drv8833(x, y):
    w, h = 230, 150
    o = [f'<rect x="{x + 4}" y="{y + 7}" width="{w}" height="{h}" rx="10" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#1e3a8a" stroke="#172554" stroke-width="2"/>',
         f'<rect x="{x + 86}" y="{y + 54}" width="58" height="40" rx="3" fill="#111"/>', text(x + w / 2, y + 112, 'DRV8833', 14, '#ffffff', 'middle', 700)]
    hs1, top = header_row(x + 64, y + 18, ['OUT1', 'OUT2', 'OUT3', 'OUT4'], 34, True, '#ffffff', 11)
    hs2, bot = header_row(x + 30, y + h - 18, ['IN1', 'IN2', 'IN3', 'IN4', 'VCC', 'GND'], 34, False, '#ffffff', 11)
    o += [hs1, hs2]
    pins = {k: (a, b, 'up') for k, (a, b) in top.items()}
    pins.update({k: (a, b, 'down') for k, (a, b) in bot.items()})
    return ''.join(o), pins


def tt_motor(x, y, name):
    o = [f'<rect x="{x + 4}" y="{y + 6}" width="150" height="66" rx="10" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="110" height="66" rx="10" fill="#fbc02d" stroke="#c49000" stroke-width="2"/>',
         f'<rect x="{x + 110}" y="{y + 8}" width="46" height="50" rx="22" fill="#cfd8dc" stroke="#90a4ae" stroke-width="2"/>',
         f'<rect x="{x + 40}" y="{y - 16}" width="14" height="18" fill="#f5f5f5" stroke="#9e9e9e"/>',
         f'<rect x="{x + 148}" y="{y + 70}" width="6" height="12" fill="#b0bec5"/><rect x="{x + 132}" y="{y + 70}" width="6" height="12" fill="#b0bec5"/>',
         text(x + 55, y + 40, name, 14, '#4e3b00', 'middle', 800)]
    return ''.join(o), {'+': (x + 135, y + 82, 'down'), '-': (x + 151, y + 82, 'down')}


def rails(x, y, w=260):
    o = [f'<rect x="{x + 3}" y="{y + 5}" width="{w}" height="78" rx="8" fill="#00000025"/>', f'<rect x="{x}" y="{y}" width="{w}" height="78" rx="8" fill="#f3efe6" stroke="#cfc6b3" stroke-width="2"/>',
         f'<path d="M{x + 26} {y + 12}H{x + w - 12}" stroke="{C["red"]}" stroke-width="3"/>', f'<path d="M{x + 26} {y + 66}H{x + w - 12}" stroke="#1e88e5" stroke-width="3"/>',
         text(x + 12, y + 18, '+', 18, C['red'], 'middle', 900), text(x + 12, y + 72, '−', 18, '#1e88e5', 'middle', 900)]
    for i in range((w - 60) // 22 + 1):
        hx = x + 40 + i * 22
        o += [f'<rect x="{hx - 3}" y="{y + 23}" width="6" height="6" fill="#8d8371"/>', f'<rect x="{hx - 3}" y="{y + 49}" width="6" height="6" fill="#8d8371"/>']
    o.append(text(x + w / 2, y + 98, '+ rail = 5.1 V (LM2596)   − rail = GND', 12, '#455a64', 'middle'))
    return ''.join(o), (lambda i: (x + 40 + i * 22, y + 26)), (lambda i: (x + 40 + i * 22, y + 52))

# ------------------------------------------------------------------ one picture
class Pic:
    def __init__(s, name, board_y, height=1100):
        s.name, s.board, s.h = name, Board(330, board_y), height
        s.parts, s.wires, s.plugs, s.used = [], [], [], {}

    def add(s, svg):
        s.parts.append(svg)

    def end(s, pin):  # plug on a module/rail pin (x, y, dir)
        h, e = housing(*pin)
        s.plugs.append(h)
        return e

    def bend(s, row, idx, col):  # plug on an S3 header pin
        s.used[(row, idx)] = col
        x, y = s.board.pin(row, idx)
        h, e = housing(x, y, 'up' if row == 'T' else 'down')
        s.plugs.append(h)
        return e

    def link(s, a, b, col):
        s.wires.append(wire(bez(a, b), col))

    def around(s, a, b, col, side, lane):  # a: module end, b: S3 end on the other header row
        bd = s.board
        x_out = bd.x - 30 - lane * 16 if side == 'left' else bd.x + BW + 30 + lane * 16
        y_top, y_bot = bd.y - 46 - lane * 12, bd.y + BH + 46 + lane * 12
        (x1, y1, d1), (x2, y2, _) = a, b
        if d1 == 'down':
            pts = [(x1, y1), (x1, y_top), (x_out, y_top), (x_out, y_bot), (x2, y_bot), (x2, y2)]
        else:
            pts = [(x1, y1), (x1, y_bot), (x_out, y_bot), (x_out, y_top), (x2, y_top), (x2, y2)]
        s.wires.append(wire(rpath(pts, 24), col))

    def path(s, pts, col):
        s.wires.append(wire(rpath(pts, 22), col))

    def save(s, title, subtitle, legend, notes):
        H = s.h
        o = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {H}" font-family="{FONT}" role="img" aria-label="{esc(title)}">',
             f'<rect width="{W}" height="{H}" fill="#e9efed"/>',
             ''.join(f'<path d="M0 {gy}H{W}" stroke="#dde5e2" stroke-width="1"/>' for gy in range(0, H, 40)),
             ''.join(f'<path d="M{gx} 0V{H}" stroke="#dde5e2" stroke-width="1"/>' for gx in range(0, W, 40)),
             text(36, 52, title, 30, '#10282c', 'start', 800), text(36, 82, subtitle, 16, '#4b676b'),
             s.board.svg(s.used), ''.join(s.parts), ''.join(s.wires), ''.join(s.plugs)]
        lx, ly = 1250, 110
        lh = 64 + len(legend) * 48 + 8
        o.append(f'<rect x="{lx}" y="{ly}" width="320" height="{lh}" rx="16" fill="#ffffff" stroke="#cfe2dc" stroke-width="2"/>')
        o.append(text(lx + 20, ly + 36, 'Connections', 18, '#10282c', 'start', 800))
        for i, (col, a, b, hint) in enumerate(legend):
            yy = ly + 68 + i * 48
            o.append(f'<path d="M{lx + 20} {yy}h28" stroke="#00000055" stroke-width="10" stroke-linecap="round"/>'
                     f'<path d="M{lx + 20} {yy}h28" stroke="{col}" stroke-width="7" stroke-linecap="round"/>')
            o.append(text(lx + 60, yy + 5, a, 15, '#10282c', 'start', 800))
            o.append(text(lx + 300, yy + 5, b, 15, '#10282c', 'end', 800))
            if hint:
                o.append(text(lx + 60, yy + 24, hint, 12, '#607d8b'))
        for i, n in enumerate(notes):
            o.append(text(lx + 4, ly + lh + 30 + i * 21, n, 13, '#4b676b'))
        o.append(text(36, H - 24, 'Module pin order can differ from yours: match the NAME printed on each pin. '
                      'The numbers on the ESP32-S3 are its GPIO numbers (DevKitC-1 layout).', 13, '#607d8b'))
        o.append('</svg>')
        open(os.path.join(OUT, s.name + '.svg'), 'w').write(''.join(o))


# ================================================================== 1. screen
p = Pic('wire-screen', 690, 1080)
svg, pins = screen(520, 110)
rs, rp, rm = rails(20, 610)
p.add(svg); p.add(rs)
x, y = rp(3)
p.link(p.end(pins['VCC']), p.end((x, y, 'up')), C['red'])
p.link(p.end(pins['GND']), p.bend('T', 0, C['black']), C['black'])
p.link(p.end(pins['CS']), p.bend('T', 16, C['yellow']), C['yellow'])
p.link(p.end(pins['RESET']), p.bend('T', 3, C['orange']), C['orange'])
p.link(p.end(pins['DC/RS']), p.bend('T', 4, C['green']), C['green'])
p.around(p.end(pins['SDI(MOSI)']), p.bend('B', 16, C['blue']), C['blue'], 'right', 1)
p.around(p.end(pins['SCK']), p.bend('B', 17, C['purple']), C['purple'], 'right', 0)
p.around(p.end(pins['LED']), p.bend('B', 0, C['white']), C['white'], 'left', 0)
p.save('Screen: 3.5" ILI9488 SPI', "Every wire from the screen's pin header to the ESP32-S3 (seen from above, USB to the right).", [
    (C['red'], 'VCC', '+ rail 5.1 V', 'from the LM2596, not 3.3 V'),
    (C['black'], 'GND', 'GND', 'top row, first pin'),
    (C['yellow'], 'CS', 'GPIO 47', 'top row'),
    (C['orange'], 'RESET', 'GPIO 1', 'top row'),
    (C['green'], 'DC/RS', 'GPIO 2', 'top row'),
    (C['blue'], 'SDI(MOSI)', 'GPIO 11', 'bottom row'),
    (C['purple'], 'SCK', 'GPIO 12', 'bottom row, keep it short'),
    (C['white'], 'LED', '3V3', 'backlight, bottom row pin 1'),
    (C['grey'], 'SDO, T_ pins', 'nothing', 'leave empty'),
], ['Keep the screen wires under ~10 cm.', 'The 1000 µF capacitor sits on the rails.'])

# ================================================================== 2. microphone
p = Pic('wire-mic', 230, 960)
svg, pins = inmp441(600, 760)
p.add(svg)
p.link(p.end(pins['VDD']), p.bend('B', 0, C['orange']), C['orange'])
p.link(p.end(pins['GND']), p.bend('B', 21, C['black']), C['black'])
p.link(p.end(pins['SCK']), p.bend('B', 4, C['blue']), C['blue'])
p.link(p.end(pins['WS']), p.bend('B', 5, C['green']), C['green'])
p.link(p.end(pins['SD']), p.bend('B', 6, C['yellow']), C['yellow'])
p.around(p.end(pins['L/R']), p.bend('T', 0, C['black']), C['black'], 'left', 0)
p.save('Microphone: INMP441 (I2S)', 'Five wires to the bottom pin row, and L/R to a GND pin.', [
    (C['orange'], 'VDD', '3V3', 'bottom row, pin 1'),
    (C['black'], 'GND', 'GND', 'bottom row, last pin'),
    (C['blue'], 'SCK', 'GPIO 5', ''),
    (C['green'], 'WS', 'GPIO 6', ''),
    (C['yellow'], 'SD', 'GPIO 7', 'the sound data'),
    (C['black'], 'L/R', 'GND', 'top row, first pin (any GND)'),
], ['L/R to GND = left channel, which', 'the firmware reads.', 'Keep the mic away from the speaker.'])

# ================================================================== 3. amplifier + speaker
p = Pic('wire-amp', 230, 1120)
svg, pins = max98357(620, 640)
rs, rp, rm = rails(20, 530)
p.add(svg); p.add(rs); p.add(speaker(720, 950))
p.link(p.end(pins['BCLK']), p.bend('B', 7, C['blue']), C['blue'])
p.link(p.end(pins['LRC']), p.bend('B', 8, C['green']), C['green'])
p.link(p.end(pins['DIN']), p.bend('B', 9, C['yellow']), C['yellow'])
p.link(p.end(pins['SD']), p.bend('B', 10, C['pink']), C['pink'])
x, y = rp(7)
p.link(p.end(pins['Vin']), p.end((x, y, 'down')), C['red'])
x, y = rm(5)
p.link(p.end(pins['GND']), p.end((x, y, 'down')), C['black'])
x, y = rm(1)
p.link(p.end((x, y, 'up')), p.bend('B', 21, C['black']), C['black'])
sp, sm = pins['SPK+'], pins['SPK-']
p.add(wire(bez((sp[0], sp[1], 'down'), (692, 886, 'up')), C['red']) + wire(bez((sm[0], sm[1], 'down'), (748, 886, 'up')), C['black']))
p.save('Amplifier: MAX98357A + speaker', 'Four sound wires to the bottom pin row; power from the 5.1 V rail.', [
    (C['blue'], 'BCLK', 'GPIO 15', 'bottom row'),
    (C['green'], 'LRC', 'GPIO 16', ''),
    (C['yellow'], 'DIN', 'GPIO 17', 'the sound data'),
    (C['pink'], 'SD', 'GPIO 18', 'amplifier on/off: needed'),
    (C['red'], 'Vin', '+ rail 5.1 V', ''),
    (C['black'], 'GND', '− rail (GND)', 'rail joined to an S3 GND pin'),
    (C['grey'], 'GAIN', 'nothing', '9 dB'),
    (C['red'], '+ / −', 'speaker', 'screw terminal, 4 Ω'),
], ['The speaker wires go ONLY to the', "amplifier's + and − terminal."])

# ================================================================== 4. distance laser
p = Pic('wire-laser', 230, 900)
svg, pins = vl53l0x(690, 620)
p.add(svg)
p.link(p.end(pins['VIN']), p.bend('B', 1, C['orange']), C['orange'])
p.link(p.end(pins['GND']), p.bend('B', 21, C['black']), C['black'])
p.link(p.end(pins['SDA']), p.bend('B', 11, C['blue']), C['blue'])
p.link(p.end(pins['SCL']), p.bend('B', 14, C['yellow']), C['yellow'])
p.save('Distance laser: VL53L0X (I2C)', 'Four wires to the bottom pin row. The sensor looks forward.', [
    (C['orange'], 'VIN', '3V3', 'bottom row, pin 2'),
    (C['black'], 'GND', 'GND', 'bottom row, last pin'),
    (C['blue'], 'SDA', 'GPIO 8', ''),
    (C['yellow'], 'SCL', 'GPIO 9', ''),
    (C['grey'], 'GPIO1, XSHUT', 'nothing', 'leave empty'),
], ['Nothing in front: BMO keeps driving.', 'Closer than 20 cm: the wheels stop.'])

# ================================================================== 5. buttons
p = Pic('wire-buttons', 230, 1000)
bp = {}
for name, cap, x in (('Mute', '#1e88e5', 560), ('Talk', '#43a047', 860), ('Stop', '#e53935', 1120)):
    svg, pp = push_button(x, 820, cap, name)
    p.add(svg)
    bp[name] = pp
p.link(p.end(bp['Mute']['A']), p.bend('B', 3, C['blue']), C['blue'])
p.link(p.end(bp['Talk']['A']), p.bend('B', 18, C['green']), C['green'])
p.link(p.end(bp['Stop']['A']), p.bend('B', 19, C['red']), C['red'])
p.link(p.end(bp['Stop']['B']), p.bend('B', 21, C['black']), C['black'])
for a_, b_ in (('Mute', 'Talk'), ('Talk', 'Stop')):
    q1, q2 = bp[a_]['B'], bp[b_]['B']
    p.add(wire(f'M{q1[0]} {q1[1]} C{q1[0]} {q1[1] - 70} {q2[0]} {q2[1] - 70} {q2[0]} {q2[1]}', C['black']))
p.save('Buttons: Mute, Talk, Stop', 'One leg to its GPIO, the other leg to GND. No resistors.', [
    (C['blue'], 'Mute', 'GPIO 4', 'microphone on/off'),
    (C['green'], 'Talk', 'GPIO 13', 'ask BMO a question'),
    (C['red'], 'Stop', 'GPIO 14', 'stops everything + wheels'),
    (C['black'], 'other legs', 'GND', 'chained, then to a GND pin'),
], ['Each button is a switch to GND; the', 'firmware turns on the pull-up inside', 'the ESP32-S3.'])

# ================================================================== 6. motor driver + motors
p = Pic('wire-motors', 640, 960)
def drv(x, y):
    w, h = 250, 150
    o = [f'<rect x="{x + 4}" y="{y + 7}" width="{w}" height="{h}" rx="10" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#1e3a8a" stroke="#172554" stroke-width="2"/>',
         f'<rect x="{x + 96}" y="{y + 50}" width="58" height="34" rx="3" fill="#111"/>', text(x + w / 2, y + 102, 'DRV8833', 14, '#ffffff', 'middle', 700)]
    h1, top = header_row(x + 74, y + 18, ['OUT1', 'OUT2', 'OUT3', 'OUT4'], 34, True, '#ffffff', 11)
    h2, bot = header_row(x + 40, y + h - 18, ['GND', 'VCC', 'IN4', 'IN3', 'IN2', 'IN1'], 34, False, '#ffffff', 11)
    o += [h1, h2]
    pins = {k: (a, b, 'up') for k, (a, b) in top.items()}
    pins.update({k: (a, b, 'down') for k, (a, b) in bot.items()})
    return ''.join(o), pins
svg, pins = drv(560, 300)
m1, mp1 = tt_motor(420, 120, 'LEFT')
m2, mp2 = tt_motor(860, 120, 'RIGHT')
rs, rp, rm = rails(20, 330)
p.add(svg); p.add(m1); p.add(m2); p.add(rs)
p.link(p.end(pins['IN1']), p.bend('T', 8, C['yellow']), C['yellow'])
p.link(p.end(pins['IN2']), p.bend('T', 7, C['green']), C['green'])
p.link(p.end(pins['IN3']), p.bend('T', 6, C['blue']), C['blue'])
p.link(p.end(pins['IN4']), p.bend('T', 5, C['purple']), C['purple'])
x, y = rp(8)
p.link(p.end(pins['VCC']), p.end((x, y, 'down')), C['red'])
x, y = rm(6)
p.link(p.end(pins['GND']), p.end((x, y, 'down')), C['black'])
x, y = rm(1)
p.link(p.end((x, y, 'down')), p.bend('T', 0, C['black']), C['black'])
for out, mp, pol, col in (('OUT1', mp1, '+', C['red']), ('OUT2', mp1, '-', C['black']), ('OUT3', mp2, '+', C['red']), ('OUT4', mp2, '-', C['black'])):
    p.link(p.end(pins[out]), (mp[pol][0], mp[pol][1], 'down'), col)
p.save('Motors: DRV8833 + two TT motors', 'Four control wires to the top pin row; motor power from the 5.1 V rail.', [
    (C['yellow'], 'IN1', 'GPIO 39', 'left wheel'),
    (C['green'], 'IN2', 'GPIO 40', 'left wheel'),
    (C['blue'], 'IN3', 'GPIO 41', 'right wheel'),
    (C['purple'], 'IN4', 'GPIO 42', 'right wheel'),
    (C['red'], 'VCC (VM)', '+ rail 5.1 V', ''),
    (C['black'], 'GND', '− rail (GND)', 'rail joined to an S3 GND pin'),
    (C['red'], 'OUT1 / OUT2', 'left motor', ''),
    (C['red'], 'OUT3 / OUT4', 'right motor', 'turns backwards? FLIPA / FLIPB'),
], ['Recommended: 4.7 kΩ from GPIO 39 to', 'GND (no wheel twitch at start-up).', 'First test with the wheels in the air.'])
print('generated', sorted(os.listdir(OUT)))

# ================================================================== 7. power
def battery_pack(x, y):
    o = [f'<rect x="{x + 4}" y="{y + 7}" width="300" height="130" rx="12" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="300" height="130" rx="12" fill="#2b2f33"/>']
    for i in range(2):
        yy = y + 20 + i * 52
        o += [f'<rect x="{x + 22}" y="{yy}" width="250" height="42" rx="20" fill="#1976d2"/>', f'<rect x="{x + 22}" y="{yy}" width="250" height="14" rx="7" fill="#ffffff" opacity=".18"/>',
              f'<rect x="{x + 272}" y="{yy + 12}" width="10" height="18" rx="3" fill="#cfd8dc"/>', text(x + 140, yy + 27, '18650  3.7 V', 13, '#ffffff', 'middle', 700)]
    o.append(text(x + 150, y + 156, '2S Li-ion pack  7.4 V', 14, '#263238', 'middle', 800))
    return ''.join(o), {'+': (x + 290, y + 20, 'up'), '-': (x + 260, y + 20, 'up')}


def bms(x, y):
    o = [f'<rect x="{x + 3}" y="{y + 6}" width="130" height="90" rx="8" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="130" height="90" rx="8" fill="#2e7d32" stroke="#1b5e20" stroke-width="2"/>',
         f'<rect x="{x + 40}" y="{y + 34}" width="24" height="20" fill="#111"/><rect x="{x + 72}" y="{y + 34}" width="24" height="20" fill="#111"/>', text(x + 65, y + 80, 'BMS 2S', 13, '#ffffff', 'middle', 800)]
    pads = {}
    for i, n in enumerate(['B-', 'B+', 'P-', 'P+']):
        px = x + 18 + i * 31
        o += [f'<rect x="{px - 9}" y="{y + 6}" width="18" height="14" rx="2" fill="#d4af37"/>', text(px, y + 31, n, 11, '#ffffff', 'middle', 700)]
        pads[n] = (px, y + 13, 'up')
    return ''.join(o), pads


def lm2596(x, y):
    w, h = 280, 150
    o = [f'<rect x="{x + 4}" y="{y + 7}" width="{w}" height="{h}" rx="10" fill="#00000030"/>', f'<rect x="{x}" y="{y}" width="{w}" height="{h}" rx="10" fill="#1565c0" stroke="#0d47a1" stroke-width="2"/>',
         f'<circle cx="{x + 150}" cy="{y + 66}" r="36" fill="#37474f"/><circle cx="{x + 150}" cy="{y + 66}" r="24" fill="#8d6e63"/><circle cx="{x + 150}" cy="{y + 66}" r="9" fill="#37474f"/>',
         f'<rect x="{x + 60}" y="{y + 46}" width="44" height="34" rx="3" fill="#111"/>',
         f'<rect x="{x + 206}" y="{y + 40}" width="28" height="40" rx="3" fill="#1e88e5" stroke="#0d47a1"/><circle cx="{x + 220}" cy="{y + 50}" r="7" fill="#d4af37"/>',
         text(x + w / 2, y + 120, 'LM2596   OUT = 5.1 V', 14, '#ffffff', 'middle', 800)]
    pads = {}
    for n, px, top in (('IN-', x + 24, True), ('IN+', x + 54, True), ('OUT+', x + 226, False), ('OUT-', x + 256, False)):
        py = y + 13 if top else y + h - 13
        o += [f'<rect x="{px - 10}" y="{py - 7}" width="20" height="14" rx="2" fill="#d4af37"/>',
              text(px, py + (21 if top else -12), n, 11, '#ffffff', 'middle', 700)]
        pads[n] = (px, py, 'up' if top else 'down')
    return ''.join(o), pads


def capacitor(cx, top, plus_hole, minus_hole):
    x = cx - 22
    o = [f'<path d="M{plus_hole[0]} {plus_hole[1]}V{top + 96}L{cx - 10} {top + 86}" fill="none" stroke="#9e9e9e" stroke-width="3"/>',
         f'<path d="M{minus_hole[0]} {minus_hole[1]}V{top + 96}L{cx + 10} {top + 86}" fill="none" stroke="#9e9e9e" stroke-width="3"/>',
         f'<rect x="{x}" y="{top}" width="44" height="88" rx="8" fill="#263238"/>', f'<rect x="{x + 30}" y="{top}" width="14" height="88" rx="6" fill="#90a4ae"/>',
         text(x + 37, top + 30, '−', 14, '#263238', 'middle', 900), text(x + 37, top + 62, '−', 14, '#263238', 'middle', 900),
         text(cx - 40, top + 40, '1000 µF', 13, '#263238', 'end', 800), text(cx - 40, top + 58, '16 V', 13, '#263238', 'end', 700),
         text(cx - 40, top + 76, '+ leg on + rail', 12, '#607d8b', 'end')]
    return ''.join(o)


def power_bank(x, y):
    return (f'<rect x="{x + 5}" y="{y + 8}" width="250" height="110" rx="18" fill="#00000030"/><rect x="{x}" y="{y}" width="250" height="110" rx="18" fill="#eceff1" stroke="#b0bec5" stroke-width="2"/>'
            + ''.join(f'<circle cx="{x + 30 + i * 16}" cy="{y + 86}" r="4" fill="#4fc3f7"/>' for i in range(4))
            + text(x + 125, y + 50, 'Power bank', 18, '#263238', 'middle', 800) + text(x + 125, y + 72, '5 V USB', 13, '#607d8b', 'middle'))


def esp32cam(x, y):
    return (f'<rect x="{x + 4}" y="{y + 7}" width="150" height="120" rx="8" fill="#00000030"/><rect x="{x}" y="{y}" width="150" height="120" rx="8" fill="#212121"/>'
            f'<rect x="{x + 14}" y="{y - 16}" width="122" height="96" rx="6" fill="#263238" stroke="#455a64"/>'
            f'<rect x="{x + 50}" y="{y - 6}" width="50" height="40" rx="4" fill="#111"/><circle cx="{x + 75}" cy="{y + 14}" r="14" fill="#37474f"/><circle cx="{x + 75}" cy="{y + 14}" r="6" fill="#1a237e"/>'
            f'<rect x="{x + 60}" y="{y + 110}" width="30" height="14" rx="3" fill="#b0bec5"/>'
            + text(x + 75, y + 70, 'ESP32-CAM', 14, '#ffffff', 'middle', 800) + text(x + 75, y + 96, 'on MB board', 12, '#b0bec5', 'middle'))


def tag(x, y, label, sub=''):
    return (f'<rect x="{x}" y="{y}" width="230" height="{50 if sub else 34}" rx="10" fill="#ffffff" stroke="#cfe2dc" stroke-width="2"/>'
            + text(x + 14, y + 22, label, 14, '#10282c', 'start', 800) + (text(x + 14, y + 41, sub, 12, '#607d8b') if sub else ''))


p = Pic('wire-power', 620, 1150)
bp_svg, bat = battery_pack(30, 230)
bm_svg, bm = bms(380, 250)
lm_svg, lm = lm2596(560, 170)
rs, rp, rm = rails(560, 440, 420)
p.add(bp_svg); p.add(bm_svg); p.add(lm_svg); p.add(rs)
p.link(p.end(bat['+']), p.end(bm['B+']), C['red'])
p.link(p.end(bat['-']), p.end(bm['B-']), C['black'])
p.link(p.end(bm['P+']), p.end(lm['IN+']), C['red'])
p.link(p.end(bm['P-']), p.end(lm['IN-']), C['black'])
x, y = rp(11)
p.link(p.end(lm['OUT+']), p.end((x, y, 'up')), C['red'])
x, y = rm(13)
p.link(p.end(lm['OUT-']), p.end((x, y, 'up')), C['black'])
p.add(capacitor(710, 350, rp(4), rm(6)))
p.add(f'<path d="M980 452H1012" stroke="{C["red"]}" stroke-width="7" stroke-linecap="round"/>'
      f'<path d="M980 506H1012" stroke="{C["black"]}" stroke-width="7" stroke-linecap="round"/>')
p.add(tag(1012, 430, '+ rail feeds:', 'screen VCC · amp Vin · motor VCC'))
p.add(tag(1012, 486, '− rail feeds:', 'their GND pins'))
xg, yg = rm(1)
p.link(p.end((xg, yg, 'down')), p.bend('T', 0, C['black']), C['black'])
p.link(p.bend('B', 0, C['orange']), (300, 960, 'up'), C['orange'])
p.add(tag(70, 960, '3.3 V from the S3', 'screen LED · mic VDD · laser VIN'))
p.add(power_bank(1000, 950))
cam_x = 680
p.add(esp32cam(cam_x, 960))
p.add(f'<rect x="{cam_x + 150}" y="{960 + 54}" width="16" height="22" rx="3" fill="#b0bec5"/>')
bx, by = p.board.x + BW, p.board.y + 146 + 15
p.add(f'<rect x="{bx + 14}" y="{by - 9}" width="30" height="18" rx="4" fill="#37474f"/>')
p.path([(bx + 44, by), (1236, by), (1236, 920), (1180, 920), (1180, 950)], '#607d8b')
p.path([(1000, 1005), (870, 1005), (870, 1025), (cam_x + 166, 1025)], '#607d8b')
p.add(text(935, 998, 'Micro-USB', 12, '#607d8b', 'middle') + text(1248, 760, 'USB-C', 12, '#607d8b', 'start'))
x5, y5 = p.board.pin('B', 20)
p.add(f'<circle cx="{x5}" cy="{y5 + 44}" r="16" fill="#ffffff" stroke="{C["red"]}" stroke-width="4"/>'
      f'<path d="M{x5 - 8} {y5 + 36}l16 16M{x5 + 8} {y5 + 36}l-16 16" stroke="{C["red"]}" stroke-width="4" stroke-linecap="round"/>'
      + text(x5, y5 + 82, '5V pin: leave EMPTY', 14, C['red'], 'middle', 800))
p.save('Power: battery, LM2596, rails, USB', 'Two sources joined only at ground: the power bank runs the computers, the battery runs the rest.', [
    (C['red'], 'Pack +', 'BMS B+', 'BMS P+ → LM2596 IN+'),
    (C['black'], 'Pack −', 'BMS B−', 'BMS P− → LM2596 IN−'),
    (C['red'], 'LM2596 OUT+', '+ rail', 'set the output to 5.1 V first'),
    (C['black'], 'LM2596 OUT−', '− rail', ''),
    (C['black'], '− rail', 'S3 GND', 'the one shared ground'),
    (C['orange'], 'S3 3V3', '3.3 V parts', 'screen LED, mic, laser'),
    ('#607d8b', 'Power bank', 'USB-C to S3', 'Micro-USB to ESP32-CAM'),
], ['Never connect the LM2596 + to the', 'ESP32-S3 5V pin while it is on USB.', 'Check BMS wiring on its own label.'])
print('power ok')
