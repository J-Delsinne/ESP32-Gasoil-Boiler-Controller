"""Eenvoudige tekenaar: maakt van 3D-modellen een schuin aanzicht als PNG.

Geen grafische kaart of extra programma nodig: de driehoeken worden zelf
ingekleurd met een dieptebuffer, en de scherpe randen worden erover getekend.
"""
import numpy as np
from PIL import Image


def _basis(direction, up):
    w = np.asarray(direction, float)
    w /= np.linalg.norm(w)
    u = np.cross(np.asarray(up, float), w)
    u /= np.linalg.norm(u)
    v = np.cross(w, u)
    return u, v, w


def render(parts, path, direction=(1.0, -1.0, 0.8), up=(0, 0, 1), size=(1100, 800), margin=40, scale=2):
    """parts: lijst van (hoekpunten Nx3, driehoeken Mx3, kleur (r, g, b))."""
    u, v, w = _basis(direction, up)
    W, H = size[0] * scale, size[1] * scale
    m = margin * scale

    proj = []
    lo = np.array([np.inf, np.inf])
    hi = -lo
    for verts, tris, color in parts:
        p = np.stack([verts @ u, verts @ v, verts @ w], axis=1)
        proj.append(p)
        lo = np.minimum(lo, p[:, :2].min(axis=0))
        hi = np.maximum(hi, p[:, :2].max(axis=0))
    span = hi - lo
    k = min((W - 2 * m) / span[0], (H - 2 * m) / span[1])
    off = np.array([(W - span[0] * k) / 2, (H - span[1] * k) / 2])

    zbuf = np.full((H, W), -np.inf)
    img = np.zeros((H, W, 4), dtype=np.uint8)
    light = 0.35 * u + 0.55 * v + 0.76 * w
    light /= np.linalg.norm(light)
    edges_to_draw = []

    for (verts, tris, color), p in zip(parts, proj):
        sx = (p[:, 0] - lo[0]) * k + off[0]
        sy = H - ((p[:, 1] - lo[1]) * k + off[1])
        sz = p[:, 2]
        a, b, c = verts[tris[:, 0]], verts[tris[:, 1]], verts[tris[:, 2]]
        n = np.cross(b - a, c - a)
        ln = np.linalg.norm(n, axis=1)
        ln[ln == 0] = 1
        n /= ln[:, None]
        facing = n @ w
        shade = 0.42 + 0.58 * np.clip(np.abs(n @ light), 0, 1)
        col = np.asarray(color, float)

        X = sx[tris]
        Y = sy[tris]
        Z = sz[tris]
        x0 = np.clip(np.floor(X.min(axis=1)).astype(int), 0, W - 1)
        x1 = np.clip(np.ceil(X.max(axis=1)).astype(int), 0, W - 1)
        y0 = np.clip(np.floor(Y.min(axis=1)).astype(int), 0, H - 1)
        y1 = np.clip(np.ceil(Y.max(axis=1)).astype(int), 0, H - 1)
        for i in range(len(tris)):
            ax, ay, bx, by, cx, cy = X[i, 0], Y[i, 0], X[i, 1], Y[i, 1], X[i, 2], Y[i, 2]
            den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
            if abs(den) < 1e-9:
                continue
            gx, gy = np.meshgrid(np.arange(x0[i], x1[i] + 1) + 0.5, np.arange(y0[i], y1[i] + 1) + 0.5)
            l1 = ((by - cy) * (gx - cx) + (cx - bx) * (gy - cy)) / den
            l2 = ((cy - ay) * (gx - cx) + (ax - cx) * (gy - cy)) / den
            l3 = 1 - l1 - l2
            inside = (l1 >= -1e-4) & (l2 >= -1e-4) & (l3 >= -1e-4)
            if not inside.any():
                continue
            z = l1 * Z[i, 0] + l2 * Z[i, 1] + l3 * Z[i, 2]
            zs = zbuf[y0[i]:y1[i] + 1, x0[i]:x1[i] + 1]
            hit = inside & (z > zs)
            if not hit.any():
                continue
            zs[hit] = z[hit]
            # Binnenkanten (van de kijker weg gericht) iets donkerder.
            f = shade[i] * (1.0 if facing[i] >= 0 else 0.86)
            px = img[y0[i]:y1[i] + 1, x0[i]:x1[i] + 1]
            px[hit, :3] = np.clip(col * f, 0, 255).astype(np.uint8)
            px[hit, 3] = 255

        # Scherpe randen: ribben waar twee vlakken een duidelijke hoek maken.
        e = np.concatenate([tris[:, [0, 1]], tris[:, [1, 2]], tris[:, [2, 0]]])
        e.sort(axis=1)
        fid = np.tile(np.arange(len(tris)), 3)
        order = np.lexsort((e[:, 1], e[:, 0]))
        e, fid = e[order], fid[order]
        same = np.all(e[1:] == e[:-1], axis=1)
        idx = np.nonzero(same)[0]
        dots = np.einsum('ij,ij->i', n[fid[idx]], n[fid[idx + 1]])
        crease = idx[dots < 0.82]
        for j in crease:
            edges_to_draw.append((sx[e[j]], sy[e[j]], sz[e[j]]))

    tol = 0.35
    for ex, ey, ez in edges_to_draw:
        length = int(np.hypot(ex[1] - ex[0], ey[1] - ey[0])) + 1
        t = np.linspace(0, 1, length + 1)
        xs = ex[0] + (ex[1] - ex[0]) * t
        ys = ey[0] + (ey[1] - ey[0]) * t
        zs = ez[0] + (ez[1] - ez[0]) * t
        for dx, dy in ((0, 0), (1, 0), (0, 1)):
            xi = np.clip(xs.astype(int) + dx, 0, W - 1)
            yi = np.clip(ys.astype(int) + dy, 0, H - 1)
            vis = zs >= zbuf[yi, xi] - tol
            img[yi[vis], xi[vis], :3] = (38, 46, 56)
            img[yi[vis], xi[vis], 3] = 255

    Image.fromarray(img, 'RGBA').resize(size, Image.LANCZOS).save(path)
