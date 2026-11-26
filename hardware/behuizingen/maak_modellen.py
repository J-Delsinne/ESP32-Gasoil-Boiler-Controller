"""Bouwt alle 3D-printbare onderdelen van de mazoutketel-sturing.

Alle maten komen uit maten.json. Uitvoer:
  stl/      de printbestanden, al in de juiste printstand (vlakke kant op het bed)
  beelden/  een schuin aanzicht van elk onderdeel
  onderdelen.json  afmetingen en volume per onderdeel

Uitvoeren:  .\\maak-modellen.ps1   (in de projectmap)
"""
import json
import math
import os

import numpy as np
import trimesh
from manifold3d import CrossSection, JoinType, Manifold

from render import render

HERE = os.path.dirname(os.path.abspath(__file__))
with open(os.path.join(HERE, 'maten.json'), encoding='utf-8') as f:
    M = json.load(f)

SEG = 72
S = M['schroeven']
VM3, DM3, VM4, DM4 = S['voorboor_m3'], S['doorvoer_m3'], S['voorboor_m4'], S['doorvoer_m4']


# ---------- bouwstenen ----------

def box(sx, sy, sz, at=(0, 0, 0)):
    return Manifold.cube([sx, sy, sz]).translate(at)


def cyl(d, h, at=(0, 0, 0), seg=SEG):
    """Cilinder langs z, onderkant op 'at'."""
    return Manifold.cylinder(h, d / 2, d / 2, seg).translate(at)


def cyl_x(d, h, at):
    """Cilinder langs +x, begin op 'at'."""
    return Manifold.cylinder(h, d / 2, d / 2, SEG).transform([[0, 0, 1, 0], [0, 1, 0, 0], [-1, 0, 0, 0]]).translate(at)


def cyl_y(d, h, at):
    """Cilinder langs +y, begin op 'at'."""
    return Manifold.cylinder(h, d / 2, d / 2, SEG).transform([[1, 0, 0, 0], [0, 0, 1, 0], [0, -1, 0, 0]]).translate(at)


def rrect(w, h, r, center=(0, 0)):
    """Rechthoek met afgeronde hoeken, als doorsnede."""
    if r <= 0:
        return CrossSection.square([w, h], True).translate(center)
    return CrossSection.square([w - 2 * r, h - 2 * r], True).offset(r, JoinType.Round, 2.0, 48).translate(center)


def circle(d, center=(0, 0), seg=SEG):
    return CrossSection.circle(d / 2, seg).translate(center)


def obround(d, half_spacing, center=(0, 0)):
    """Sleufgat: twee cirkels met diameter d, elk half_spacing uit het midden langs x."""
    two = circle(d, (-half_spacing, 0)) + circle(d, (half_spacing, 0))
    return two.hull().translate(center)


# ---------- gedeelde indeling van de kast ----------

K = M['kast']
WI, HI, DI, T = K['breedte_binnen'], K['hoogte_binnen'], K['diepte_binnen'], K['wand']
POST = 11.0                      # hoekzuil voor de dekselschroeven
RAIL_X0 = 8.0
RAIL_L = M['din_rail']['lengte']
RAIL_Y = M['din_rail']['hoogte_midden']
PLATE_X0, PLATE_Y0, PLATE_W, PLATE_H = 12.0, 142.0, 256.0, 140.0
PLATE_BOSS_H = 8.0
PLATE_MOUNT = [(6, 6), (PLATE_W - 6, 6), (6, PLATE_H - 6), (PLATE_W - 6, PLATE_H - 6),
               (PLATE_W / 2, 6), (PLATE_W / 2, PLATE_H - 6)]
POST_CENTERS = [(POST / 2, POST / 2), (WI - POST / 2, POST / 2), (POST / 2, HI - POST / 2), (WI - POST / 2, HI - POST / 2)]
GLAND_230 = [(35 + i * 42, 48) for i in range(K['wartels_230v'])]                  # (x, z) in de bodem
# Sensorkabels komen rechtsboven binnen, naast het rasterveld en boven de ESP32. Zo lopen ze
# nergens door de zone van de DIN-rail, die daardoor de volle breedte van de kast kan gebruiken.
GLAND_LV = [(243 + (i % 2) * 22, 20 + (i // 2) * 20) for i in range(K['wartels_laagspanning'])]  # (y, z) in de rechterwand

RB, EB, OB = M['relaisbord'], M['esp32_klemmenbord'], M['optocouplermodule']
RELAY_AT = (6.0, 27.0)                                           # hoek van het relaisbord op de plaat
ESP_AT = (PLATE_W - 6.0 - EB['lengte'], 22.0)
# Optocouplers: linksboven, boven het relaisbord. De 230V-klemmen wijzen naar links
# (naar de wand waarlangs de 230V-draden omhoog komen), de uitgangen naar de ESP32.
OPTO_AT = (16.0, PLATE_H - 4.0 - OB['breedte'])
BOARDS = ((RB, RELAY_AT), (EB, ESP_AT), (OB, OPTO_AT))


def board_holes(board, at):
    cx, cy = at[0] + board['lengte'] / 2, at[1] + board['breedte'] / 2
    dx, dy = board['gat_afstand_lang'] / 2, board['gat_afstand_kort'] / 2
    return [(cx - dx, cy - dy), (cx + dx, cy - dy), (cx - dx, cy + dy), (cx + dx, cy + dy)]


# ---------- de kast ----------

def kast_bak():
    c = (WI / 2, HI / 2)
    b = rrect(WI + 2 * T, HI + 2 * T, 6, c).extrude(DI + T).translate((0, 0, -T))
    b -= rrect(WI, HI, 3, c).extrude(DI + 1)

    # Hoekzuilen voor de dekselschroeven.
    for px, py in POST_CENTERS:
        b += box(POST, POST, DI, (px - POST / 2, py - POST / 2, 0))
    for px, py in POST_CENTERS:
        b -= cyl(VM4, 22, (px, py, DI - 21))

    # Ophangogen, buiten de afgesloten ruimte. Niet dikker maar wel steviger: het oog
    # loopt breed uit naar de wand (geen scherpe hoek waar het kan inscheuren) en twee
    # schoren steunen het af tegen de zijwand, zodat het niet kan doorbuigen.
    ear_w, ear_h, ear_t = 21.2, 44.0, 5.0
    z0 = -T + ear_t
    for ey in (34, HI - 34):
        for side in (-1, 1):
            wall = -T if side < 0 else WI + T               # buitenvlak van de zijwand
            tip = rrect(ear_w + T, ear_h, 6, (wall + side * (ear_w - T) / 2, ey))          # het oog zelf
            root = CrossSection.square([T + 1, ear_h + 20], True).translate((wall - side * (T - 1) / 2, ey))  # brede aanzet, blijft in de wand
            b += (tip + root).hull().extrude(ear_t).translate((0, 0, -T))
            for gy in (ey - 20.5, ey + 17.0):                 # twee schoren, schroef ertussen
                pts = [(wall, gy, z0 - 0.5), (wall + side * 18, gy, z0 - 0.5), (wall, gy, z0 + 30),
                       (wall, gy + 3.5, z0 - 0.5), (wall + side * 18, gy + 3.5, z0 - 0.5), (wall, gy + 3.5, z0 + 30)]
                b += Manifold.hull_points(pts)
            b -= cyl(5.5, 8, (wall + side * 11.5, ey, -T - 1))

    # Sokkels voor de DIN-rail (M4, schroef snijdt zelf draad).
    for bx in (RAIL_X0 + 30, RAIL_X0 + RAIL_L / 2, RAIL_X0 + RAIL_L - 30):
        b += cyl(14, 4, (bx, RAIL_Y, 0))
        b -= cyl(VM4, 4 + T, (bx, RAIL_Y, -T + 1.0))   # steekt boven de sokkel uit, zodat het gat open is

    # Sokkels voor de montageplaat (M3).
    for mx, my in PLATE_MOUNT:
        x, y = PLATE_X0 + mx, PLATE_Y0 + my
        b += cyl(10, PLATE_BOSS_H, (x, y, 0))
        b -= cyl(VM3, PLATE_BOSS_H + T, (x, y, -T + 1.0))

    # Wartelopeningen met een vliesje aan de buitenkant: snij alleen open wat je gebruikt.
    skin = 0.8
    for x, z in GLAND_230:
        b -= cyl_y(20.4, T + 0.2, (x, -T + skin, z))
    for y, z in GLAND_LV:
        b -= cyl_x(12.4, T + 0.2, (WI - 1, y, z))
    return b


def kast_deksel():
    c = (WI / 2, HI / 2)
    d = rrect(WI + 2 * T, HI + 2 * T, 6, c).extrude(T)
    lip = (rrect(WI - 0.7, HI - 0.7, 2.7, c) - rrect(WI - 0.7 - 3.6, HI - 0.7 - 3.6, 1.2, c)).extrude(5).translate((0, 0, T))
    for px, py in POST_CENTERS:
        lip -= box(POST + 1.4, POST + 1.4, 6, (px - POST / 2 - 0.7, py - POST / 2 - 0.7, T - 0.5))
    d += lip
    for px, py in POST_CENTERS:
        d -= cyl(DM4, T + 2, (px, py, -1))
    return d


PLATE_T = 3.2
SPACER_FOOT, SPACER_POST = 3.0, 6.0


def montageplaat():
    """Vlakke plaat met een raster van gaatjes op 10 mm. De borden staan op losse,
    verstelbare afstandsbussen: je zet ze zelf waar de gaten van je bord zitten."""
    cs = rrect(PLATE_W, PLATE_H, 3, (PLATE_W / 2, PLATE_H / 2))
    for x, y in PLATE_MOUNT:
        cs -= circle(DM3, (x, y), 24)
    for gy in range(10, int(PLATE_H) - 5, 10):
        for gx in range(8, int(PLATE_W) - 5, 10):
            if all(math.hypot(gx - mx, gy - my) > 7.5 for mx, my in PLATE_MOUNT):
                cs -= circle(DM3, (gx, gy), 24)
    return cs.extrude(PLATE_T)


def afstandsbus():
    """Losse afstandsbus op een voetje met een sleuf. Met de sleuf en door het voetje te
    draaien bereik je vanuit een gaatje in de plaat elke plaats tussen 7,5 en 16,5 mm
    ervandaan; met gaatjes op 10 mm is dat elke plaats op de plaat."""
    foot = (circle(10, (0, 0)) + circle(10, (16.5, 0))).hull().extrude(SPACER_FOOT)
    a = foot + cyl(8, SPACER_POST, (0, 0, SPACER_FOOT))
    a -= cyl(VM3, SPACER_FOOT + SPACER_POST + 1, (0, 0, -0.5))
    a -= (circle(DM3, (7.5, 0), 24) + circle(DM3, (16.5, 0), 24)).hull().extrude(SPACER_FOOT + 1).translate((0, 0, -0.5))
    return a


def afstandsbussen(n=16):
    """Een bedvulling: n afstandsbussen naast elkaar."""
    one = afstandsbus()
    out = Manifold()
    for i in range(n):
        out += one.translate(((i % 4) * 30.0, (i // 4) * 14.0, 0))
    return out


# ---------- tanksensor (A02YYUW) ----------

TS = M['tanksensor']
TS_TH = 6.0                                                        # dikte van de bovenplaat
TS_BORE = TS['draad_buitendiameter'] + 2 * TS['draad_speling']     # binnenmaat van de schroefkap
TS_OD = TS_BORE + 2 * TS['wand']                                   # buitenmaat van basis en kap
TS_COVER_SCREWS = [(48.5 * math.cos(math.radians(a)), 48.5 * math.sin(math.radians(a))) for a in (45, 135, 225, 315)]
TS_THREAD_SEG = 120                                                # hoeken per omwenteling van de draad
TS_TOOTH_TIP = 1.2                                                 # breedte van de tandtop
TS_TOOTH_STEEP = 0.37                                              # steile flank: terugval per mm tanddiepte


def tandprofiel(u):
    """Hoe ver de draad van de kap naar binnen steekt, op plaats u (0..spoed) langs de as.

    Zaagtand: de kant naar het bed (naar de bovenplaat) loopt op onder 45 graden en print dus
    zonder ondersteuning; de kant naar de opening is steil. De tand vult maar een deel van de
    groef in de hals: zo past hij ook als het profiel van de hals iets afwijkt.
    """
    depth = TS['tand_diepte']
    if u < depth:
        return u
    if u < depth + TS_TOOTH_TIP:
        return depth
    steep = TS_TOOTH_STEEP * depth
    if u < depth + TS_TOOTH_TIP + steep:
        return depth * (1 - (u - depth - TS_TOOTH_TIP) / steep)
    return 0.0


def binnendraad(length):
    """De holte met rechtse binnendraad: wat uit een massief stuk wordt weggesneden.

    'length' in hele millimeters, zodat de vlakjes van opeenvolgende lagen op elkaar aansluiten.
    """
    pitch, n = TS['draad_spoed'], TS_THREAD_SEG
    pts = []
    for k in range(n):
        phi = 2 * math.pi * k / n
        r = TS_BORE / 2 - tandprofiel((-k / n * pitch) % pitch)   # bij een vaste hoek loopt u op met z
        pts.append((r * math.cos(phi), r * math.sin(phi)))
    turns = length / pitch
    divisions = turns * n
    assert abs(divisions - round(divisions)) < 1e-6, 'lengte van de draad moet een veelvoud zijn van spoed/%d' % n
    return CrossSection([pts]).extrude(length, round(divisions), 360.0 * turns)


def draad_inloop(z_top):
    """Schuine inloop van 45 graden aan de open kant: de draad begint geleidelijk."""
    r, d = TS_BORE / 2, TS['tand_diepte']
    return Manifold.cylinder(d + 0.6, r - d - 0.2, r + 0.4, 144).translate((0, 0, z_top - d - 0.5))


def tanksensor_basis(met_draad=True):
    """Basis van de tanksensor, getekend in printstand: bovenplaat op het bed, opening naar boven.

    Met draad: schroefkap die over de hals van de tank draait. Zonder draad: vlakke schijf
    voor op de bestaande dop.
    """
    th = TS_TH
    if met_draad:
        depth = TS['kap_diepte']
        assert depth == int(depth), 'kap_diepte moet een heel getal zijn'
        r, d, pocket = TS_BORE / 2, TS['tand_diepte'], 4.0
        b = cyl(TS_OD, th + depth, seg=144)
        for i in range(16):                                        # ribbels om de kap vast te nemen
            a = 2 * math.pi * i / 16
            b += cyl(4.0, th + depth, (TS_OD / 2 * math.cos(a), TS_OD / 2 * math.sin(a), 0), 24)
        cav = binnendraad(int(depth) + 1).translate((0, 0, th))
        # Tegen de bovenplaat: draadvrije ruimte voor de pakking, daarna loopt de draad schuin aan.
        cav += cyl(TS_BORE + 0.1, pocket + 0.01, (0, 0, th), 144)
        cav += Manifold.cylinder(d, r, r - d, 144).translate((0, 0, th + pocket))
        cav += draad_inloop(th + depth)
        b -= cav
    else:
        b = cyl(TS_OD, th, seg=144)
    # Uitsparing in de plaat voor de twee omvormers.
    b -= obround(20.0, 17.0).extrude(th + 2).translate((0, 0, -1))
    for sx in (-36.3, 36.3):
        if met_draad:
            b -= cyl(VM3, 5.2, (sx, 0, -0.2))
        else:
            b -= cyl(DM3, th + 2, (sx, 0, -1))
    for x, y in TS_COVER_SCREWS:
        b -= cyl(VM3, 5.2, (x, y, -0.2))
    return b


def tanksensor_kap():
    """Ronde kap over de sensor. Getekend met de open kant onder; de wartel zit op +y."""
    h, wall = 30.0, 2.4
    outline = cyl(TS_OD, h, seg=144)
    k = outline - cyl(TS_OD - 2 * wall, h - wall, (0, 0, -0.01), 144)
    for x, y in TS_COVER_SCREWS:
        k += cyl(10.5, h - wall, (x, y, 0)) ^ outline
    # Vlak stuk in de ronde wand, zodat de wartel en zijn moer vlak aanliggen.
    k += box(22, 4.6, h, (-11, TS_OD / 2 - wall - 1.7, 0))
    for x, y in TS_COVER_SCREWS:
        k -= cyl(DM3, 8, (x, y, -1))
        k -= cyl(6.6, h, (x, y, 6))          # schroef en schroevendraaier gaan hierdoor
    k -= cyl_y(12.4, 10, (0, TS_OD / 2 - wall - 4, 15))          # wartel M12
    return k


def tank_draadtest():
    """Proefring met dezelfde binnendraad als de basis, in dezelfde printstand."""
    h = 14
    t = cyl(TS_OD, h, seg=144)
    return t - binnendraad(h + 2).translate((0, 0, -1)) - draad_inloop(h)


def tankhals():
    """De hals van de tank volgens de opgemeten maten, in het assenstelsel van de basis.

    Alleen om de passing na te rekenen; het tandprofiel is geschat op de foto (zaagtand met
    de vlakke kant naar de tank). De rand van de hals ligt op z = 0, de tank op +z.
    """
    pitch, n, h = TS['draad_spoed'], TS_THREAD_SEG, TS['hals_hoogte']
    root, crest = TS['hals_kerndiameter'] / 2, TS['draad_buitendiameter'] / 2
    slope, tip, flat = 5.5, 1.0, 0.5

    def out(u):
        if u < slope:
            return u / slope
        if u < slope + tip:
            return 1.0
        if u < slope + tip + flat:
            return 1 - (u - slope - tip) / flat
        return 0.0

    pts = []
    for k in range(n):
        phi = 2 * math.pi * k / n
        r = root + (crest - root) * out((-k / n * pitch) % pitch)
        pts.append((r * math.cos(phi), r * math.sin(phi)))
    length = 32
    neck = CrossSection([pts]).extrude(length, round(length / pitch * n), 360.0 * length / pitch)
    neck = neck.translate((0, 0, 3)) + cyl(2 * root, h + 10, seg=144)
    return neck - cyl(TS['hals_binnendiameter'], h + 12, (0, 0, -1), 144)


# ---------- sensoren ----------

def buitenvoeler():
    hh = 70.0
    c = (0.0, 22.0)
    b = box(44, 3, hh, (-22, 0, 0)) + box(3, 13, hh, (-1.5, 2.9, 0)) + cyl(14, hh, (c[0], c[1], 0))
    b -= cyl(7.4, hh - 14 - 4, (c[0], c[1], 14))     # ruimte rond de voeler
    b -= cyl(6.3, 14.2, (c[0], c[1], -0.1))          # klemdeel onderaan
    for ang in (45, 135):                             # ventilatiesleuven
        b -= box(22, 2.2, 30, (-11, -1.1, 0)).rotate((0, 0, ang)).translate((c[0], c[1], 26))
    for ang in (90, 210, 330):                        # klemvingers
        b -= box(9, 1.2, 11.1, (0, -0.6, -0.1)).rotate((0, 0, ang)).translate((c[0], c[1], 0))
    groove = (cyl(17, 4, (c[0], c[1], 4)) - cyl(12.2, 4, (c[0], c[1], 4))) ^ box(20, 12, 4, (-10, 19.5, 4))
    b -= groove                                       # groef voor een kabelbinder
    for sx in (-16, 16):
        b -= cyl_y(4.5, 5, (sx, -1, 35))
    return b


def leidingklem(d):
    r = d / 2
    wx = min(r * 0.9, 15.0)
    top = r + 10.0
    yb = math.sqrt(r * r - wx * wx) - 0.8
    cs = rrect(2 * wx, top - yb, 2.5, (0, (top + yb) / 2))
    cs = cs - circle(d + 0.3, seg=120) - circle(6.6, (0, r + 3.0))
    b = cs.extrude(50)
    big = CrossSection.square([2 * wx + 4, top + 2 - (yb + 3)], False).translate((-wx - 2, yb + 3))
    inner = rrect(2 * (wx - 1.2), 100, 2, (0, top - 1.2 - 50))
    for z0 in (7, 33):                                # groeven voor slangenklemmen
        b -= (big - inner).extrude(10).translate((0, 0, z0))
    return b


def dht_bakje():
    b = rrect(46, 30, 3).extrude(18) - rrect(42, 26, 1.5).extrude(17).translate((0, 0, 2))
    for sx in (-1, 1):
        b += box(7, 8, 14, (sx * 17.5 - 3.5, -4, 2))
    for sx in (-1, 1):
        b -= cyl(VM3, 11, (sx * 17.5, 0, 5.2))
    for x in range(-9, 10, 6):                        # ventilatiesleuven in beide lange wanden
        b -= box(2, 34, 9, (x - 1, -17, 5))
    b -= box(6, 5, 9, (19, -12.5, 10))                # kabeluitgang
    for sx in (-8, 8):
        b -= cyl(4, 4, (sx, 8, -1))                   # bevestiging aan de muur
    return b


def dht_deksel():
    d = rrect(46, 30, 3).extrude(2)
    lip = (rrect(41.6, 25.6, 1.3) - rrect(38.4, 22.4, 0.8)).extrude(2).translate((0, 0, 2))
    for sx in (-1, 1):
        lip -= box(9, 10, 3, (sx * 17.5 - 4.5, -5, 1.5))
    d += lip
    for sx in (-1, 1):
        d -= cyl(DM3, 4, (sx * 17.5, 0, -1))
    for y in (-8, -4, 4, 8):
        d -= box(20, 1.6, 4, (-10, y - 0.8, -1))
    return d


# ---------- uitvoer ----------

def to_arrays(man):
    mesh = man.to_mesh()
    return np.asarray(mesh.vert_properties)[:, :3].astype(float), np.asarray(mesh.tri_verts).astype(int)


def on_bed(man):
    """Zet het onderdeel met zijn laagste punt op z = 0 en in de hoek van het bed."""
    bb = man.bounding_box()
    return man.translate((-bb[0], -bb[1], -bb[2]))


GREY = (214, 219, 225)
PARTS = []


def emit(name, man, title, material, note, view=(1.0, -1.0, 0.8), up=(0, 0, 1), count=1, pieces=1):
    man = on_bed(man)
    assert man.status().name == 'NoError', (name, man.status())
    assert man.volume() > 0, name
    v, f = to_arrays(man)
    tm = trimesh.Trimesh(v, f, process=False)
    assert tm.is_watertight, name
    # Eén samenhangend stuk, zonder losse delen of dichtgegroeide holtes (bv. een schroefgat dat bovenaan dicht zit).
    assert len(man.decompose()) == pieces, '%s: %d delen in plaats van %d' % (name, len(man.decompose()), pieces)
    tm.export(os.path.join(HERE, 'stl', name + '.stl'))
    render([(v, f, GREY)], os.path.join(HERE, 'beelden', name + '.png'), direction=view, up=up)
    bb = man.bounding_box()
    size = [round(bb[3] - bb[0], 1), round(bb[4] - bb[1], 1), round(bb[5] - bb[2], 1)]
    PARTS.append({'bestand': name + '.stl', 'naam': title, 'aantal': count, 'materiaal': material,
                  'maat_mm': size, 'volume_cm3': round(man.volume() / 1000, 1), 'opmerking': note})
    print('%-26s %6.1f x %6.1f x %5.1f mm  %7.1f cm3' % (name, size[0], size[1], size[2], man.volume() / 1000))


def opbouw():
    """Beeld van de kast met de onderdelen erin, om de indeling te tonen."""
    parts = []

    def add(man, color):
        v, f = to_arrays(man)
        parts.append((v, f, color))

    add(kast_bak(), GREY)
    plate_z = PLATE_BOSS_H
    add(montageplaat().translate((PLATE_X0, PLATE_Y0, plate_z)), (236, 238, 241))
    metal, blue, green, dark, orange, white = (150, 158, 166), (58, 120, 200), (52, 128, 92), (70, 78, 88), (218, 128, 52), (240, 240, 236)
    add(box(RAIL_L, 35, 7.5, (RAIL_X0, RAIL_Y - 17.5, 4)), metal)
    z0 = 11.5
    x = RAIL_X0 + 2
    # De rail zoals gebouwd (hoofdstuk 06): aardklem en strook X1, de voeding, strook X2 en strook X3.
    clamp = {'g': (150, 158, 166), 'b': (58, 120, 200), 'pe': (72, 168, 96)}

    def strip(kinds):
        nonlocal x
        add(box(7.4, 40, 34, (x, RAIL_Y - 20, z0)), white)              # eindsteun
        x += 8
        for kind in kinds:
            add(box(4.8, 62, 40, (x, RAIL_Y - 31, z0)), clamp[kind])
            x += 5.2
        x += 2

    strip(('pe',) + ('b', 'g') * 4 + ('b',) * 6)                         # X1: PE, P0, BR, P1, P2 (N en L), TS, S1, S2
    add(box(36 - 0.6, 90, 58, (x, RAIL_Y - 45, z0)), dark)               # voeding 5 V
    x += 36 + 3
    strip(('b',) * 8)                                                    # X2: laagspanning
    x += 4
    strip(('b',) * 6)                                                    # X3: reserve
    bz = plate_z + PLATE_T + SPACER_FOOT + SPACER_POST
    for board, at in BOARDS:                                            # de afstandsbussen onder elk bord
        cx = at[0] + board['lengte'] / 2
        for hx, hy in board_holes(board, at):
            sp = afstandsbus() if hx < cx else afstandsbus().rotate((0, 0, 180))
            add(sp.translate((PLATE_X0 + hx, PLATE_Y0 + hy, plate_z + PLATE_T)), (246, 196, 92))
    rx, ry = PLATE_X0 + RELAY_AT[0], PLATE_Y0 + RELAY_AT[1]
    add(box(RB['lengte'], RB['breedte'], 1.6, (rx, ry, bz)), (40, 96, 170))
    for i in range(8):
        add(box(15, 19, 15.5, (rx + 4 + i * 16.2, ry + 14, bz + 1.6)), blue)
        add(box(15.4, 8, 10, (rx + 3.8 + i * 16.2, ry + 2, bz + 1.6)), (40, 110, 190))
    ox, oy = PLATE_X0 + OPTO_AT[0], PLATE_Y0 + OPTO_AT[1]
    add(box(OB['lengte'], OB['breedte'], 1.6, (ox, oy, bz)), (56, 150, 84))
    add(box(8, 20.5, 10, (ox + 1, oy + (OB['breedte'] - 20.5) / 2, bz + 1.6)), (70, 170, 96))
    add(box(8, 25.5, 10, (ox + OB['lengte'] - 9, oy + (OB['breedte'] - 25.5) / 2, bz + 1.6)), (70, 170, 96))
    ex, ey = PLATE_X0 + ESP_AT[0], PLATE_Y0 + ESP_AT[1]
    add(box(EB['lengte'], EB['breedte'], 1.6, (ex, ey, bz)), green)
    add(box(EB['lengte'] - 8, 8, 9, (ex + 4, ey + 1, bz + 1.6)), (64, 150, 110))
    add(box(EB['lengte'] - 8, 8, 9, (ex + 4, ey + EB['breedte'] - 9, bz + 1.6)), (64, 150, 110))
    add(box(55, 28, 1.6, (ex + 11, ey + 17.5, bz + 12)), dark)
    add(box(18, 16, 3, (ex + 44, ey + 23.5, bz + 13.6)), metal)
    render(parts, os.path.join(HERE, 'beelden', 'opbouw.png'), direction=(0.42, 0.34, 1.0), up=(0, 1, 0), size=(1200, 1000))


def tank_opbouw():
    """Doorsnede van de tanksensor op de hals van de tank, om te tonen hoe alles op elkaar zit."""
    th, seal = TS_TH, 3.0
    cap = tanksensor_basis(True)
    # Draai de hals tot zijn draad in die van de kap valt.
    angle = min(range(0, 360, 10), key=lambda a: (cap ^ tankhals().rotate((0, 0, a)).translate((0, 0, th + seal))).volume())
    neck = tankhals().rotate((0, 0, angle)).translate((0, 0, th + seal))
    # Van printstand naar gebruik: omkeren, rand van de hals op z = 0.
    use = lambda m: m.transform([[1, 0, 0, 0], [0, -1, 0, 0], [0, 0, -1, 0]]).translate((0, 0, th + seal))
    top = th + seal
    roof = cyl(190, 4, (0, 0, -TS['hals_hoogte'] - 14), 96) - cyl(TS['hals_binnendiameter'], 6, (0, 0, -TS['hals_hoogte'] - 15), 96)
    gasket = cyl(96, seal) - cyl(TS['hals_binnendiameter'] + 1, seal + 2, (0, 0, -1))
    sensor = box(63.6, 29.6, 12.5, (-31.8, -14.8, top))
    for sx in (-36.3, 36.3):
        sensor += cyl(9, 3, (sx, 0, top))
    for sx in (-17, 17):
        sensor += cyl(18, 5.5, (sx, 0, top - 5.5))
    cover = tanksensor_kap().translate((0, 0, top))
    half = Manifold.cube([300, 300, 300]).translate((-150, 0, -150))      # de achterste helft blijft staan
    tank, black, dark, blue = (238, 232, 214), (40, 42, 46), (70, 78, 88), (190, 205, 225)
    parts = []
    for man, color in ((use(neck) + roof, tank), (gasket, black), (use(cap), GREY), (sensor, dark), (cover, blue)):
        v, f = to_arrays(man ^ half)
        parts.append((v, f, color))
    render(parts, os.path.join(HERE, 'beelden', 'tank_opbouw.png'), direction=(0.25, -1.0, 0.3), up=(0, 0, 1), size=(1200, 900))


def main():
    for d in ('stl', 'beelden'):
        os.makedirs(os.path.join(HERE, d), exist_ok=True)
    front = dict(view=(0.45, 0.4, 1.0), up=(0, 1, 0))
    kast = 'PETG of ASA, liefst vlamvertragend'

    emit('kast_bak', kast_bak(), 'Kast: bak', kast, 'Rug op het bed, geen ondersteuning. 4 wanden, 25 % vulling.', **front)
    emit('kast_deksel', kast_deksel(), 'Kast: deksel', kast, 'Vlakke kant op het bed.', view=(0.5, -0.9, 0.9))
    emit('montageplaat', montageplaat(), 'Montageplaat', 'PETG of ASA', 'Vlakke plaat met gaatjes op 10 mm. De borden komen op losse afstandsbussen.', view=(0.5, -0.9, 0.9))
    emit('afstandsbus', afstandsbus(), 'Afstandsbus, verstelbaar', 'PETG of ASA', 'Los te plaatsen. 12 nodig (4 per bord), print er 16.', view=(0.8, -1.0, 0.9), count=16)
    emit('afstandsbussen_16x', afstandsbussen(16), 'Afstandsbussen, 16 stuks in één keer', 'PETG of ASA', 'Dezelfde afstandsbus, 16 keer op één bed.', view=(0.8, -1.0, 0.9), pieces=16)
    emit('tanksensor_basis_' + TS['draad'], tanksensor_basis(True), 'Tanksensor: schroefkap met binnendraad ' + TS['draad'], 'PETG',
         'Draait over de hals van de vrije tankopening. Bovenplaat op het bed, opening naar boven, geen ondersteuning.', view=(0.7, -1.0, 1.1))
    emit('tanksensor_basis_vlak', tanksensor_basis(False), 'Tanksensor: vlakke basis', 'PETG',
         'Alternatief: schijf voor op de bestaande dop van de tank, na boren.', view=(0.9, -1.0, 0.75))
    emit('tanksensor_kap', tanksensor_kap().transform([[1, 0, 0, 0], [0, -1, 0, 0], [0, 0, -1, 0]]), 'Tanksensor: kap', 'PETG',
         'Bovenkant op het bed, open kant naar boven.', view=(0.9, -1.0, 0.9))
    emit('tank_draadtest', tank_draadtest(), 'Tank: draadtest', 'PETG',
         'Proefring om de schroefdraad op de hals te passen voor je de basis print. De kant die op het bed lag komt boven.', view=(0.7, -1.0, 1.1))
    emit('buitenvoeler', buitenvoeler(), 'Houder buitenvoeler', 'ASA (of PETG), wit of lichtgrijs', 'Rechtop printen zoals getekend, geen ondersteuning.', view=(1.0, 0.9, 0.5))
    for d in M['leidingdiameters']:
        emit('leidingklem_%d' % d, leidingklem(d), 'Leidingklem %d mm' % d, 'ASA of ABS (PETG wordt te zacht op een hete leiding)',
             'Houdt een DS18B20 tegen de leiding. Rechtop printen.', view=(1.0, -0.8, 0.6))
    emit('dht11_bakje', dht_bakje(), 'DHT11: bakje', 'PETG', 'Voor de sensor van de stookruimte.', view=(0.8, -1.0, 0.9))
    emit('dht11_deksel', dht_deksel(), 'DHT11: deksel', 'PETG', 'Vlakke kant op het bed.', view=(0.8, -1.0, 0.9))
    opbouw()
    tank_opbouw()

    with open(os.path.join(HERE, 'onderdelen.json'), 'w', encoding='utf-8') as f:
        json.dump(PARTS, f, ensure_ascii=False, indent=2)
    biggest = max(PARTS, key=lambda p: max(p['maat_mm'][:2]))
    assert max(biggest['maat_mm'][:2]) <= 345, 'Te groot voor een printbed van 350 mm: ' + biggest['bestand']
    print('\n%d onderdelen. Grootste voetafdruk: %s (%s mm).' % (len(PARTS), biggest['bestand'], ' x '.join(str(x) for x in biggest['maat_mm'][:2])))


if __name__ == '__main__':
    main()
