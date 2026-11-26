"""Maakt het etiket voor de binnenkant van het deksel: aansluitschema en klemmenlijst.

De klembenamingen zijn die van de gebouwde kast (zie de foto's van 26-11-2026).
Uitvoer, in deze map:
  deksel-etiket.html   om te printen: A4 liggend, schaal 100 %
  deksel-etiket.svg    dezelfde tekening als los beeld

Uitvoeren in de projectmap:  .\\.venv\\Scripts\\python.exe hardware\\maak_etiket.py
"""
import os

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 250, 187                                   # maat van het etiket in mm
INK, MUT = '#111111', '#555555'
C_L, C_N, C_PE = '#8a5425', '#1565c0', '#2e7d32'  # fase, nul, aarding
C_5V, C_3V, C_RED, C_YEL, C_GRN, C_DAT = '#e07000', '#7b3fb5', '#c62828', '#c79a00', '#2e7d32', '#00838f'

o = []


def line(d, color=INK, w=0.5, dash=None):
    extra = ' stroke-dasharray="%s"' % dash if dash else ''
    o.append('<path d="%s" fill="none" stroke="%s" stroke-width="%g" stroke-linecap="round" stroke-linejoin="round"%s/>' % (d, color, w, extra))


def txt(x, y, s, size=2.5, anchor='start', bold=False, color=INK, mono=False):
    a = '' if anchor == 'start' else ' text-anchor="%s"' % anchor
    b = ' font-weight="700"' if bold else ''
    f = ' font-family="Consolas, \'Courier New\', monospace"' if mono else ''
    o.append('<text x="%g" y="%g" font-size="%g" fill="%s"%s%s%s>%s</text>' % (x, y, size, color, a, b, f, s))


def rect(x, y, w, h, fill='none', stroke=INK, sw=0.35, rx=0, dash=None):
    extra = ' stroke-dasharray="%s"' % dash if dash else ''
    r = ' rx="%g"' % rx if rx else ''
    o.append('<rect x="%g" y="%g" width="%g" height="%g" fill="%s" stroke="%s" stroke-width="%g"%s%s/>' % (x, y, w, h, fill, stroke, sw, r, extra))


def dot(x, y, color=INK):
    o.append('<circle cx="%g" cy="%g" r="0.8" fill="%s"/>' % (x, y, color))


# ---------- kader en kop ----------
rect(0.4, 0.4, W - 0.8, H - 0.8, 'none', INK, 0.6, 2.5)
txt(7, 10.2, 'MAZOUTKETEL-STURING', 5.6, bold=True)
txt(7, 15.2, 'Aansluitschema en klemmenlijst', 3.1, color=MUT)
rect(152, 3.6, 91, 13.6, '#f3f3f3', INK, 0.35, 1.5)
txt(155, 8.2, 'Voeding', 2.3, color=MUT)
txt(175, 8.2, '230 V~  50 Hz', 2.6, bold=True)
txt(155, 11.9, 'Voorzekering', 2.3, color=MUT)
txt(175, 11.9, 'max. 6 A', 2.6, bold=True)
txt(155, 15.6, 'Uitgangen', 2.3, color=MUT)
txt(175, 15.6, 'BR · P1 · P2: relais, 230 V~', 2.6, bold=True)
line('M7 19.5 H243', INK, 0.5)

# ---------- aansluitschema ----------
txt(7, 24.6, 'AANSLUITSCHEMA', 2.8, bold=True)
rect(6, 27, 238, 43.4, 'none', MUT, 0.35, 1.5, '1.6 1.2')
txt(242, 30.4, 'in de kast', 2.1, 'end', color=MUT)

YG, YC, YB = 58.0, 63.0, 69.0                    # groepsrij, klemrij, onderkant van de strook
Y_N, Y_L = 31.0, 35.0                             # nul- en faserail in de kast

# Strook X1 (230 V)
X1 = [('PE', ['']), ('P0', ['N', 'L']), ('BR', ['N', 'L']), ('P1', ['N', 'L']), ('P2', ['N', 'L']),
      ('TS', ['1', '2']), ('S1', ['1', '2']), ('S2', ['1', '2'])]
X1_X0, X1_W = 10.0, 7.0
FILL = {'N': '#dbe9fb', 'L': '#ecdfd3', '1': '#fdeccd', '2': '#fdeccd', '': '#d8efc6'}
cx = {}
x = X1_X0
for name, subs in X1:
    gw = X1_W * len(subs)
    rect(x, YG, gw, YC - YG, '#e9e9e9', INK, 0.35)
    if name == 'PE':
        # aardingsteken
        m = x + gw / 2
        line('M%g %g V%g M%g %g H%g M%g %g H%g M%g %g H%g' % (m, YG + 1.0, YG + 2.4, m - 1.6, YG + 2.4, m + 1.6, m - 1.0, YG + 3.2, m + 1.0, m - 0.4, YG + 4.0, m + 0.4), INK, 0.4)
    else:
        txt(x + gw / 2, YG + 3.7, name, 3.0, 'middle', bold=True)
    for i, sub in enumerate(subs):
        rect(x + i * X1_W, YC, X1_W, YB - YC, FILL[sub], INK, 0.35)
        txt(x + i * X1_W + X1_W / 2, YC + 4.2, sub, 2.7, 'middle')
        cx[(name, sub)] = x + i * X1_W + X1_W / 2
    x += gw
X1_END = x
txt(X1_END + 1.5, YC + 1.4, 'X1', 3.0, bold=True)
txt(X1_END + 1.5, YC + 4.6, '230 V~', 2.0, color=MUT)

# Strook X2 (laagspanning) en X3 (reserve)
X2 = ['5V', 'GN', '3V', 'T+', 'TK', 'BT', 'TN', 'DH']
X2_X0, X2_W = 128.0, 8.0
rect(X2_X0, YG, X2_W * len(X2), YC - YG, '#e9e9e9', INK, 0.35)
txt(X2_X0 + X2_W * len(X2) / 2, YG + 3.6, 'laagspanning  5 V / 3,3 V', 2.3, 'middle', color=MUT)
c2 = {}
for i, name in enumerate(X2):
    rect(X2_X0 + i * X2_W, YC, X2_W, YB - YC, '#ffffff', INK, 0.35)
    txt(X2_X0 + i * X2_W + X2_W / 2, YC + 4.2, name, 2.7, 'middle', bold=True)
    c2[name] = X2_X0 + i * X2_W + X2_W / 2
X2_END = X2_X0 + X2_W * len(X2)
txt(X2_END + 1.5, YC + 3.6, 'X2', 3.0, bold=True)
X3_X0, X3_W = 204.0, 5.5
rect(X3_X0, YG, X3_W * 6, YC - YG, '#e9e9e9', INK, 0.35)
txt(X3_X0 + X3_W * 3, YG + 3.6, 'reserve', 2.3, 'middle', color=MUT)
for i in range(6):
    rect(X3_X0 + i * X3_W, YC, X3_W, YB - YC, '#ffffff', INK, 0.35)
    txt(X3_X0 + i * X3_W + X3_W / 2, YC + 4.2, str(i + 1), 2.5, 'middle', color=MUT)
txt(X3_X0 + X3_W * 6 + 1.2, YC + 3.6, 'X3', 3.0, bold=True)

# --- inwendig, 230 V ---
PSU_N, PSU_L = 124.0, 128.0
line('M%g %g H%g' % (cx[('P0', 'N')], Y_N, PSU_N), C_N)
line('M%g %g V%g H%g' % (cx[('P0', 'L')], YG, Y_L, PSU_L), C_L)
txt(cx[('P0', 'N')] - 1.2, Y_N - 0.9, 'N', 2.2, 'end', color=C_N)
txt(cx[('P0', 'L')] + 1.2, Y_L + 3.4, 'L', 2.2, color=C_L)
for name in ('P0', 'BR', 'P1', 'P2'):
    xn = cx[(name, 'N')]
    line('M%g %g V%g' % (xn, Y_N, YG), C_N)
    if name != 'P0':
        dot(xn, Y_N, C_N)
for k, name in enumerate(('BR', 'P1', 'P2')):
    xl = cx[(name, 'L')]
    dot(xl, Y_L, C_L)
    # relaiscontact (maakcontact, open getekend)
    line('M%g %g V%g M%g %g L%g %g M%g %g V%g' % (xl, Y_L, 41.5, xl - 2.6, 42.2, xl, 48.0, xl, 48.0, YG), C_L)
    txt(xl + 1.3, 46.0, 'K%d' % (k + 1), 2.3, bold=True)
for k, name in enumerate(('TS', 'S1', 'S2')):
    x1, x2 = cx[(name, '1')], cx[(name, '2')]
    dot(x1, Y_L, C_L)
    line('M%g %g V%g' % (x1, Y_L, YG), C_L)
    # optocoupler: blokje met diode
    line('M%g %g V%g' % (x2, YG, 50.5), C_L)
    rect(x2 - 2.4, 44.0, 4.8, 6.5, '#ffffff', INK, 0.35, 0.6)
    line('M%g %g L%g %g L%g %g Z M%g %g H%g' % (x2 - 1.3, 48.6, x2 + 1.3, 48.6, x2, 46.2, x2 - 1.3, 46.2, x2 + 1.3), INK, 0.35)
    line('M%g %g V%g' % (x2, 44.0, Y_N), C_N)
    dot(x2, Y_N, C_N)
    txt(x2 + 3.0, 48.6, 'OC%d' % (k + 1), 2.0, color=MUT)

# --- inwendig, voeding en ESP32 ---
rect(120, 38, 22, 10, '#ffffff', INK, 0.4, 1)
txt(131, 42.3, 'Voeding', 2.4, 'middle', bold=True)
txt(131, 45.8, '230 V~ / 5 V', 2.0, 'middle', color=MUT)
line('M%g %g V38' % (PSU_N, Y_N), C_N)
line('M%g %g V38' % (PSU_L, Y_L), C_L)
line('M%g 48 V%g' % (c2['5V'], YG), C_5V)
line('M%g 48 V%g' % (c2['GN'], YG), INK)
rect(146, 38, 46, 10, '#ffffff', INK, 0.4, 1)
txt(169, 44.2, 'ESP32-WROOM-32', 2.6, 'middle', bold=True)
line('M142 43 H146', C_5V)
for name, color in (('3V', C_3V), ('T+', C_RED), ('TK', C_YEL), ('BT', C_YEL), ('TN', C_GRN), ('DH', C_DAT)):
    line('M%g 48 V%g' % (c2[name], YG), color)
# de twee optrekweerstanden van 4,7 kOhm
for y, target, xr in ((51.0, 'TK', c2['T+'] + 1.6), (54.6, 'BT', c2['TK'] + 1.6)):
    line('M%g %g H%g' % (c2['T+'], y, c2[target]), INK, 0.35)
    rect(xr, y - 1.1, 4.8, 2.2, '#ffffff', INK, 0.35)
    txt(xr + 2.4, y + 0.6, '4k7', 1.6, 'middle')
    dot(c2['T+'], y, C_RED)
    dot(c2[target], y, C_YEL)

# --- uitwendig, 230 V ---
xe = cx[('PE', '')]
line('M%g %g V76' % (xe, YB), C_PE)
line('M%g 76 H%g M%g 77.2 H%g M%g 78.4 H%g' % (xe - 2.4, xe + 2.4, xe - 1.5, xe + 1.5, xe - 0.6, xe + 0.6), C_PE, 0.5)
txt(xe, 83.0, 'Aarding', 2.2, 'middle')

xn, xl = cx[('P0', 'N')], cx[('P0', 'L')]
line('M%g %g V88' % (xn, YB), C_N)
line('M%g %g V74 M%g 80 V88' % (xl, YB, xl), C_L)
rect(xl - 1.1, 74, 2.2, 6, '#ffffff', C_L, 0.45)                    # zekering
txt(xl + 2.0, 78.0, '6 A', 2.1, color=MUT)
txt(xn, 91.6, 'N', 2.4, 'middle', bold=True, color=C_N)
txt(xl, 91.6, 'L', 2.4, 'middle', bold=True, color=C_L)
txt((xn + xl) / 2, 95.6, 'Net 230 V~', 2.4, 'middle', bold=True)

xn, xl = cx[('BR', 'N')], cx[('BR', 'L')]
line('M%g %g V79' % (xn, YB), C_N)
line('M%g %g V79' % (xl, YB), C_L)
rect(xn - 3.2, 79, xl - xn + 6.4, 8, '#ffffff', INK, 0.45, 1)
txt((xn + xl) / 2, 84.0, 'Brander', 2.4, 'middle', bold=True)
txt((xn + xl) / 2, 91.0, 'via omschakelaar', 1.8, 'middle', color=MUT)
txt((xn + xl) / 2, 93.8, '+ LS1 en BRC', 1.8, 'middle', color=MUT)

for name, label in (('P1', 'CV-pomp'), ('P2', 'Boilerpomp')):
    xn, xl = cx[(name, 'N')], cx[(name, 'L')]
    m = (xn + xl) / 2
    line('M%g %g V80.6' % (xn, YB), C_N)
    line('M%g %g V80.6' % (xl, YB), C_L)
    o.append('<circle cx="%g" cy="83.4" r="4.5" fill="#ffffff" stroke="%s" stroke-width="0.45"/>' % (m, INK))
    txt(m, 84.4, 'M', 3.0, 'middle', bold=True)
    txt(m, 91.6, label, 2.4, 'middle', bold=True)

for name, l1, l2, note in (('TS', 'Kamer-', 'thermostaat', 'dicht = vraag'), ('S1', 'Auto /', 'Manueel', 'dicht = Auto'),
                           ('S2', 'Storing', 'brander', 'dicht = storing')):
    x1, x2 = cx[(name, '1')], cx[(name, '2')]
    m = (x1 + x2) / 2
    line('M%g %g V79 H%g M%g 79 L%g 76.6 M%g %g V79 H%g' % (x1, YB, x1 + 1.6, x1 + 1.6, x2 - 1.2, x2, YB, x2 - 1.6), C_L)
    txt(m, 84.0, l1, 2.3, 'middle', bold=True)
    txt(m, 87.0, l2, 2.3, 'middle', bold=True)
    txt(m, 90.6, note, 1.9, 'middle', color=MUT)
txt((cx[('TS', '1')] + cx[('S2', '2')]) / 2, 95.6, 'potentiaalvrije contacten · op de klemmen staat 230 V~', 1.9, 'middle', color=C_RED)

# --- uitwendig, sensoren ---
Y_GND, Y_3V, Y_TP = 73.4, 76.6, 79.8
BOX_Y, BOX_H, BOX_W = 91.0, 12.5, 26.0
boxes = [  # (x, titel, ondertitel, plusrail, signaalklem, signaalkleur, (pinnamen))
    (122.0, '4 × DS18B20', 'ketel · vat · aanvoer · retour', 'T+', 'TK', C_YEL, ('rood', 'geel', 'zwart')),
    (155.0, 'DS18B20', 'buiten', 'T+', 'BT', C_YEL, ('rood', 'geel', 'zwart')),
    (185.0, 'A02YYUW', 'tankniveau', '3V', 'TN', C_GRN, ('rood', 'groen', 'zwart')),
    (215.0, 'DHT11', 'stookruimte', '3V', 'DH', C_DAT, ('VCC', 'DATA', 'GND')),
]
plus = {'T+': (Y_TP, C_RED), '3V': (Y_3V, C_3V)}
gnd_x = [b[0] + 21 for b in boxes]
line('M%g %g H%g' % (c2['GN'], Y_GND, max(gnd_x)), INK)
line('M%g %g V%g' % (c2['GN'], YB, Y_GND), INK)
for rail, (y, color) in plus.items():
    xs = [b[0] + 5 for b in boxes if b[3] == rail] + [c2[rail]]
    line('M%g %g H%g' % (min(xs), y, max(xs)), color)
    line('M%g %g V%g' % (c2[rail], YB, y), color)
    dot(c2[rail], y, color)
lanes = {'TK': 83.0, 'BT': 86.0, 'TN': 86.0, 'DH': 83.0}
for bx, title, sub, rail, sig, color, pins in boxes:
    rect(bx, BOX_Y, BOX_W, BOX_H, '#ffffff', INK, 0.45, 1)
    for off, pin in zip((5, 13, 21), pins):
        txt(bx + off, BOX_Y + 3.0, pin, 1.9, 'middle', color=MUT)
    txt(bx + BOX_W / 2, BOX_Y + 7.2, title, 2.5, 'middle', bold=True)
    txt(bx + BOX_W / 2, BOX_Y + 10.6, sub, 1.9, 'middle', color=MUT)
    y, pc = plus[rail]
    line('M%g %g V%g' % (bx + 5, BOX_Y, y), pc)
    if bx + 5 != min([b[0] + 5 for b in boxes if b[3] == rail] + [c2[rail]]) and bx + 5 != max([b[0] + 5 for b in boxes if b[3] == rail] + [c2[rail]]):
        dot(bx + 5, y, pc)
    line('M%g %g V%g' % (bx + 21, BOX_Y, Y_GND), INK)
    if bx + 21 != max(gnd_x):
        dot(bx + 21, Y_GND, INK)
    line('M%g %g V%g H%g V%g' % (c2[sig], YB, lanes[sig], bx + 13, BOX_Y), color)

# legende onder het schema
lx, ly = 7.0, 108.6
for color, label in ((C_L, 'fase (L)'), (C_N, 'nul (N)'), (C_PE, 'aarding'), (INK, 'massa (GND)'),
                     (C_RED, '+3,3 V sensoren'), (C_3V, '+3,3 V'), (C_5V, '+5 V'), (C_YEL, 'signaal')):
    line('M%g %g H%g' % (lx, ly - 0.8, lx + 6), color, 0.7)
    txt(lx + 7.2, ly, label, 2.0, color=MUT)
    lx += 10.5 + len(label) * 1.12
txt(243, ly, 'K1–K3 = relais · OC1–OC3 = optocoupler · 4k7 = 4,7 kΩ', 2.0, 'end', color=MUT)
line('M7 111.6 H243', INK, 0.5)

# ---------- klemmenlijst ----------
TY = 119.5
txt(7, TY - 2.7, 'KLEMMENLIJST', 2.8, bold=True)


def table(x, y, widths, title, rows, rh=5.0):
    total = sum(widths)
    rect(x, y, total, rh, '#222222', '#222222', 0.3)
    xx = x
    for w, head in zip(widths, title):
        txt(xx + 1.6, y + 3.5, head, 2.3, bold=True, color='#ffffff')
        xx += w
    for r, row in enumerate(rows):
        yy = y + rh * (r + 1)
        rect(x, yy, total, rh, '#f4f4f4' if r % 2 else '#ffffff', INK, 0.25)
        xx = x
        for c, (w, cell) in enumerate(zip(widths, row)):
            txt(xx + 1.6, yy + 3.5, cell, 2.5, bold=(c == 0))
            xx += w
    xx = x
    for w in widths[:-1]:
        xx += w
        line('M%g %g V%g' % (xx, y, y + rh * (len(rows) + 1)), INK, 0.25)
    rect(x, y, total, rh * (len(rows) + 1), 'none', INK, 0.4)
    return y + rh * (len(rows) + 1)


yA = table(7, TY, (19, 36, 59), ('X1 · 230 V~', 'Functie', 'Aansluiten'), [
    ('PE', 'Aarding', 'Aardgeleider, geel-groen'),
    ('P0   N · L', 'Voeding toestel', 'Net 230 V~ · N blauw, L bruin · max. 6 A'),
    ('BR   N · L', 'Brander', 'Geschakelde 230 V~ naar de brander'),
    ('P1   N · L', 'Circulatiepomp CV', 'Geschakelde 230 V~ naar de pomp'),
    ('P2   N · L', 'Circulatiepomp boiler', 'Geschakelde 230 V~ naar de pomp'),
    ('TS   1 · 2', 'Kamerthermostaat', 'Contact · dicht = warmtevraag'),
    ('S1   1 · 2', 'Auto / Manueel', 'Contact · dicht = Auto (sturing actief)'),
    ('S2   1 · 2', 'Storing brander', 'Contact · dicht = storing'),
])
txt(7, yA + 4.2, 'TS, S1 en S2: alleen een potentiaalvrij contact aansluiten.', 2.2, color=C_RED)
txt(7, yA + 7.6, 'Op deze klemmen staat 230 V~. Sluit er geen spanning van buiten op aan.', 2.2, color=C_RED)

table(127, TY, (13, 41, 62), ('X2', 'Functie', 'Aansluiten'), [
    ('5V', '+5 V', 'Inwendig: ESP32 en relaisbord'),
    ('GN', 'Massa (GND)', 'Zwart van alle sensoren · GND van de DHT11'),
    ('3V', '+3,3 V', 'Rood van de tanksensor · VCC van de DHT11'),
    ('T+', '+3,3 V temperatuursensoren', 'Rood van alle DS18B20-sensoren'),
    ('TK', 'Temperatuur ketel', 'Geel van ketel, buffervat, aanvoer en retour'),
    ('BT', 'Temperatuur buiten', 'Geel van de buitenvoeler'),
    ('TN', 'Tankniveau', 'Groen van de A02YYUW (blauw blijft los)'),
    ('DH', 'Temperatuur en vocht', 'DATA van de DHT11'),
    ('X3', 'Reserve, klem 1 tot 6', 'Niet aangesloten'),
])

# ---------- voet ----------
FY = H - 10.8
rect(7, FY, 236, 7.2, '#fff3c4', INK, 0.4, 1.2)
line('M11.2 %g L14.4 %g H8.0 Z' % (FY + 1.8, FY + 6.0), INK, 0.45)
txt(11.2, FY + 5.4, '!', 2.6, 'middle', bold=True)
txt(17, FY + 4.7, '230 V~  Maak de kast spanningsloos voor je ze opent: schakel de kring van de ketel uit in het verdeelbord.', 2.5, bold=True)
txt(241, FY + 4.7, 'mazoutketel.local', 2.3, 'end', mono=True)

body = '\n'.join(o)
svg = ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 %d %d" width="%dmm" height="%dmm" '
       'font-family="Arial, Helvetica, sans-serif">\n<rect width="%d" height="%d" fill="#ffffff"/>\n%s\n</svg>' % (W, H, W, H, W, H, body))
with open(os.path.join(HERE, 'deksel-etiket.svg'), 'w', encoding='utf-8', newline='\n') as f:
    f.write(svg + '\n')
html = '''<!doctype html>
<html lang="nl">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>Etiket voor het deksel</title>
<style>
  @page { size: A4 landscape; margin: 10mm; }
  html, body { margin: 0; background: #ffffff; color: #111; }
  body { font-family: Arial, Helvetica, sans-serif; padding: 6mm; display: flex; flex-direction: column; align-items: center; gap: 4mm; }
  .hint { font-size: 11pt; max-width: 250mm; margin: 0; }
  svg { width: %dmm; height: %dmm; max-width: none; }
  @media screen and (max-width: 260mm) { svg { width: 100%%; height: auto; } }
  @media print { .hint { display: none; } body { padding: 0; } }
</style>
</head>
<body>
<p class="hint"><b>Printen:</b> A4, liggend, schaal 100 %% (niet "passend maken"). Het etiket is %d × %d mm. Knip het uit langs de rand en kleef het aan de binnenkant van het deksel.</p>
%s
</body>
</html>
''' % (W, H, W, H, svg)
with open(os.path.join(HERE, 'deksel-etiket.html'), 'w', encoding='utf-8', newline='\n') as f:
    f.write(html)
print('deksel-etiket.html en deksel-etiket.svg geschreven (%d elementen)' % len(o))
