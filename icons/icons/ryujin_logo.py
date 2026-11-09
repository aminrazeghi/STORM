"""Ryujin logo v3: full emblem + compact icon from the original Great-Wave drawing.

Water   -> banded contours of a velocity-like scalar (area-targeted bands).
Lines   -> evenly spaced streamlines of the original's flow-line orientation field,
           constant stroke width, denser through the curl, kept out of foam pockets.
Foam/ink-> traced from the original; detached droplets removed.
"""
import sys, math
import numpy as np, cv2
from PIL import Image
import potrace

SRC = "/mnt/user-data/uploads/Hokusai-Inspired_Turquoise_Wave_Curl.png"
OUT = sys.argv[1] if len(sys.argv) > 1 else "."
ell = lambda k: cv2.getStructuringElement(cv2.MORPH_ELLIPSE, (k, k))

PAL = ["#0A2463", "#173A9A", "#1B63C9", "#1B8FD8", "#22C3D6",
       "#3DDBA8", "#A7E36A", "#F5D547", "#F79A3A", "#E8483B"]
INK, FOAM = "#0B1F3A", "#FBF2E2"

# ------------------------------------------------------------------ masks
rgba = np.array(Image.open(SRC).convert("RGBA")).astype(np.float32)
A = rgba[..., 3] / 255
im = rgba[..., :3] * A[..., None] + 255 * (1 - A[..., None])
u8 = im.astype(np.uint8)
hsv = cv2.cvtColor(u8, cv2.COLOR_RGB2HSV).astype(np.float32)
Hh, S, V = hsv[..., 0] * 2, hsv[..., 1] / 255, hsv[..., 2] / 255

def keep_big(m, amin):
    n, lab, st, _ = cv2.connectedComponentsWithStats(m.astype(np.uint8), 8)
    return np.isin(lab, [i for i in range(1, n) if st[i, cv2.CC_STAT_AREA] > amin])

def largest(m):
    n, lab, st, _ = cv2.connectedComponentsWithStats(m.astype(np.uint8), 8)
    i = 1 + np.argmax(st[1:, cv2.CC_STAT_AREA])
    return lab == i

fg = largest(A > 0.85)                       # main emblem only -> detached droplets gone
fg = cv2.morphologyEx(fg.astype(np.uint8), cv2.MORPH_CLOSE, ell(3)).astype(bool)
foam = fg & (V > 0.80) & ((S < 0.30) | ((Hh > 15) & (Hh < 70)))
foam = keep_big(cv2.morphologyEx(foam.astype(np.uint8), cv2.MORPH_OPEN, ell(7)), 300)
water = fg & ~foam
d_bg = cv2.distanceTransform(fg.astype(np.uint8), cv2.DIST_L2, 5)
d_foam = cv2.distanceTransform((~foam).astype(np.uint8), cv2.DIST_L2, 5)
edge_ink = water & (d_bg <= 13) & (d_foam <= 15)
water_core = keep_big(cv2.morphologyEx((water & ~edge_ink).astype(np.uint8),
                                       cv2.MORPH_OPEN, ell(9)), 400)
ink = keep_big(fg & ~foam & ~water_core, 220)
big_water = keep_big(water_core, 1500)
Lc = cv2.cvtColor(u8, cv2.COLOR_RGB2LAB)[..., 0].astype(np.float32)
th = cv2.morphologyEx(Lc, cv2.MORPH_TOPHAT, ell(11))
orig_lines = water_core & (th > 28)

ys, xs = np.where(fg)
cx, cy = (xs.min() + xs.max()) / 2, (ys.min() + ys.max()) / 2
side = max(np.ptp(xs), np.ptp(ys)) + 40
VB = (cx - side / 2, cy - side / 2, side, side)
yy, xx = np.mgrid[0:fg.shape[0], 0:fg.shape[1]].astype(np.float32)

# ------------------------------------------------------------------ scalar field
val = im[..., 1] * 0.7 + im[..., 2] * 0.3
src = water_core & ~cv2.dilate(orig_lines.astype(np.uint8), ell(5)).astype(bool)
w = src.astype(np.float32)
q = cv2.GaussianBlur(val * w, (0, 0), 24) / (cv2.GaussianBlur(w, (0, 0), 24) + 1e-6)
qn = (q - q[water_core].min()) / (np.ptp(q[water_core]) + 1e-6)
crest = np.exp(-np.hypot(xx - 880, (yy - 300) * 1.15) / 260.0)     # hotspot at the crest
barrel_low = np.exp(-np.hypot(xx - 760, yy - 640) / 170.0)         # tame lower-barrel glow
qf = 0.62 * qn + 0.55 * crest - 0.22 * barrel_low
qf = cv2.GaussianBlur(qf.astype(np.float32), (0, 0), 7)

# band areas (fraction of water), cold -> hot.  blues dominate, red localized.
FRAC = [0.19, 0.15, 0.12, 0.11, 0.10, 0.08, 0.07, 0.06, 0.065, 0.055]

def levels_for(frac, mask):
    c = np.cumsum(frac)[:-1]
    return np.quantile(qf[mask], c)

# ------------------------------------------------------------------ tracing
def trace(mask, turd=40, alpha=1.15, blur=1.2):
    m = cv2.GaussianBlur(mask.astype(np.float32), (0, 0), blur) > 0.5
    path = potrace.Bitmap(~m).trace(turdsize=turd, alphamax=alpha, opticurve=True, opttolerance=0.4)
    out = []
    for curve in path:
        sp = curve.start_point
        d = [f"M{sp.x:.1f},{sp.y:.1f}"]
        for seg in curve.segments:
            if seg.is_corner:
                d.append(f"L{seg.c.x:.1f},{seg.c.y:.1f}L{seg.end_point.x:.1f},{seg.end_point.y:.1f}")
            else:
                d.append(f"C{seg.c1.x:.1f},{seg.c1.y:.1f} {seg.c2.x:.1f},{seg.c2.y:.1f} "
                         f"{seg.end_point.x:.1f},{seg.end_point.y:.1f}")
        out.append("".join(d) + "Z")
    return "".join(out)

# ------------------------------------------------------------------ orientation field
def orientation_field(lines_mask, domain, sig=22):
    m = cv2.GaussianBlur(lines_mask.astype(np.float32), (0, 0), 2.0)
    gx = cv2.Sobel(m, cv2.CV_32F, 1, 0, ksize=3)
    gy = cv2.Sobel(m, cv2.CV_32F, 0, 1, ksize=3)
    wgt = domain.astype(np.float32) + 1e-3
    def sm(a):
        return cv2.GaussianBlur(a * wgt, (0, 0), sig) / cv2.GaussianBlur(wgt, (0, 0), sig)
    Jxx, Jxy, Jyy = sm(gx * gx), sm(gx * gy), sm(gy * gy)
    # dominant gradient angle; lines run perpendicular to it
    theta = 0.5 * np.arctan2(2 * Jxy, Jxx - Jyy) + np.pi / 2
    return np.cos(theta).astype(np.float32), np.sin(theta).astype(np.float32)

def streamlines(domain, vx, vy, dsep_fn, step=1.5, min_len=70, max_len=2400):
    H, W = domain.shape
    cell = 8
    grid = {}
    lines = []

    def near(x, y, dmin, own=None):
        cx_, cy_ = int(x // cell), int(y // cell)
        r = int(math.ceil(dmin / cell))
        d2 = dmin * dmin
        for i in range(cx_ - r, cx_ + r + 1):
            for j in range(cy_ - r, cy_ + r + 1):
                for (px_, py_, lid) in grid.get((i, j), ()):
                    if lid == own:
                        continue
                    if (px_ - x) ** 2 + (py_ - y) ** 2 < d2:
                        return True
        return False

    def inside(x, y):
        xi, yi = int(x), int(y)
        return 0 <= xi < W and 0 <= yi < H and domain[yi, xi]

    def direction(x, y, prev):
        xi, yi = int(x), int(y)
        dx, dy = vx[yi, xi], vy[yi, xi]
        if prev is not None and dx * prev[0] + dy * prev[1] < 0:
            dx, dy = -dx, -dy
        return dx, dy

    def integrate(x, y, sgn, lid):
        pts = []
        prev = None
        d0 = direction(x, y, None)
        prev = (d0[0] * sgn, d0[1] * sgn)
        for _ in range(int(max_len / step)):
            dx, dy = direction(x, y, prev)
            mx, my = x + 0.5 * step * dx, y + 0.5 * step * dy
            if not inside(mx, my):
                break
            dx2, dy2 = direction(mx, my, (dx, dy))
            nx, ny = x + step * dx2, y + step * dy2
            if not inside(nx, ny):
                break
            if dx2 * prev[0] + dy2 * prev[1] < 0.93:   # too sharp a turn
                break
            if near(nx, ny, 0.45 * dsep_fn(nx, ny), own=lid):
                break
            prev = (dx2, dy2)
            x, y = nx, ny
            pts.append((x, y))
        return pts

    from collections import deque
    def try_seed(sx, sy):
        if not inside(sx, sy) or near(sx, sy, 0.95 * dsep_fn(sx, sy)):
            return None
        lid = len(lines)
        fwd = integrate(sx, sy, 1, lid)
        bwd = integrate(sx, sy, -1, lid)
        pts = bwd[::-1] + [(sx, sy)] + fwd
        if len(pts) * step < min_len:
            return None
        lines.append(pts)
        for (px_, py_) in pts[::2]:
            grid.setdefault((int(px_ // cell), int(py_ // cell)), []).append((px_, py_, lid))
        return pts

    grid_seeds = [(x, y) for y in range(0, H, 9) for x in range(0, W, 9) if domain[y, x]]
    grid_seeds.sort(key=lambda p: dsep_fn(*p))
    queue = deque()
    def push_offsets(pts):
        for k in range(0, len(pts) - 1, 6):
            x, y = pts[k]; x2, y2 = pts[k + 1]
            tx, ty = x2 - x, y2 - y; n = math.hypot(tx, ty) or 1
            nx, ny = -ty / n, tx / n
            dd = dsep_fn(x, y)
            queue.append((x + nx * dd, y + ny * dd)); queue.append((x - nx * dd, y - ny * dd))
    gi = 0
    while True:
        if queue:
            sx, sy = queue.popleft()
        elif gi < len(grid_seeds):
            sx, sy = grid_seeds[gi]; gi += 1
        else:
            break
        pts = try_seed(sx, sy)
        if pts:
            push_offsets(pts)
    return lines

def smooth_path(pts, spacing=10):
    p = np.asarray(pts)
    seg = np.hypot(*np.diff(p, axis=0).T)
    s = np.r_[0, np.cumsum(seg)]
    n = max(4, int(s[-1] / spacing))
    t = np.linspace(0, s[-1], n)
    p = np.c_[np.interp(t, s, p[:, 0]), np.interp(t, s, p[:, 1])]
    # light smoothing, ends pinned
    for _ in range(2):
        p[1:-1] = 0.25 * p[:-2] + 0.5 * p[1:-1] + 0.25 * p[2:]
    # Catmull-Rom -> cubic Bezier
    d = [f"M{p[0,0]:.1f},{p[0,1]:.1f}"]
    P = np.vstack([p[0], p, p[-1]])
    for i in range(1, len(P) - 2):
        p0, p1, p2, p3 = P[i - 1], P[i], P[i + 1], P[i + 2]
        c1 = p1 + (p2 - p0) / 6
        c2 = p2 - (p3 - p1) / 6
        d.append(f"C{c1[0]:.1f},{c1[1]:.1f} {c2[0]:.1f},{c2[1]:.1f} {p2[0]:.1f},{p2[1]:.1f}")
    return "".join(d)

def svg(bands, cols, lines_d, line_w, line_op, ink_d, foam_d, foam_stroke, title):
    x0, y0, s_, _ = VB
    out = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{x0:.0f} {y0:.0f} {s_:.0f} {s_:.0f}" '
           f'width="1024" height="1024">', f"<title>{title}</title>", '<g id="contours">']
    for c, d in zip(cols, bands):
        out.append(f'<path fill="{c}" fill-rule="evenodd" d="{d}"/>')
    out.append("</g>")
    if lines_d:
        out.append(f'<path id="streamlines" fill="none" stroke="#FFFFFF" stroke-opacity="{line_op}" '
                   f'stroke-width="{line_w}" stroke-linecap="round" stroke-linejoin="round" d="{lines_d}"/>')
    if ink_d:
        out.append(f'<path id="ink" fill="{INK}" fill-rule="evenodd" d="{ink_d}"/>')
    out.append(f'<path id="foam" fill="{FOAM}" fill-rule="evenodd" stroke="{INK}" '
               f'stroke-width="{foam_stroke}" stroke-linejoin="round" paint-order="stroke" d="{foam_d}"/>')
    out.append("</svg>")
    return "\n".join(out)

CURL = (870.0, 500.0)
def curl_dist(x, y):
    return math.hypot(x - CURL[0], (y - CURL[1]) * 1.1)

# ================================================================== FULL EMBLEM
def full():
    levels = levels_for(FRAC, big_water)
    bands = [trace(water_core, turd=60)] + [trace(big_water & (qf >= lv), turd=500) for lv in levels]
    # report band area fractions
    fr = [np.mean((qf[big_water] >= a) & (qf[big_water] < b))
          for a, b in zip([-1e9, *levels], [*levels, 1e9])]
    print("band fractions:", " ".join(f"{f:.3f}" for f in fr))

    # lines run under the foam outline, but skip the small water pockets inside claws
    domain = cv2.erode(big_water.astype(np.uint8), ell(9)).astype(bool) & (d_foam > 5)
    domain = keep_big(cv2.morphologyEx(domain.astype(np.uint8), cv2.MORPH_OPEN, ell(15)), 7000)
    vx, vy = orientation_field(orig_lines, big_water)
    def dsep(x, y):
        r = curl_dist(x, y)
        return 21 + 15 * min(1.0, max(0.0, (r - 240) / 260))   # 21 px in curl -> 36 px outside
    sl = streamlines(domain, vx, vy, dsep)
    print("streamlines:", len(sl))
    lines_d = "".join(smooth_path(p) for p in sl)
    s = svg(bands, PAL, lines_d, 2.6, 0.5, trace(ink, turd=20, alpha=1.0),
            trace(foam, turd=30, alpha=1.0), 5, "Ryujin emblem")
    open(f"{OUT}/ryujin_emblem.svg", "w").write(s)

# ================================================================== COMPACT ICON
def icon():
    # bold foam: blur away claws and spray, keep the big crest shapes
    f = cv2.GaussianBlur(foam.astype(np.float32), (0, 0), 11) > 0.5
    f = cv2.morphologyEx(f.astype(np.uint8), cv2.MORPH_OPEN, ell(25)).astype(bool)
    f = keep_big(f, 4000) & fg
    sil = cv2.GaussianBlur(fg.astype(np.float32), (0, 0), 4) > 0.5
    sil = largest(sil)
    wat = sil & ~f
    wat = keep_big(cv2.morphologyEx(wat.astype(np.uint8), cv2.MORPH_OPEN, ell(21)), 4000)
    f = sil & ~wat                                       # foam fills whatever water lost
    f = keep_big(cv2.morphologyEx(f.astype(np.uint8), cv2.MORPH_OPEN, ell(15)), 3000)
    wat = sil & ~f
    frac = [0.36, 0.25, 0.19, 0.12, 0.08]
    cols = [PAL[0], PAL[2], PAL[4], PAL[7], PAL[9]]
    c = np.cumsum(frac)[:-1]
    qi = cv2.GaussianBlur((0.35 * qn + 0.9 * crest).astype(np.float32), (0, 0), 14)
    lv = np.quantile(qi[wat], c)
    bands = [trace(wat, turd=200, blur=3)] + \
            [trace(wat & (qi >= l), turd=3000, blur=6) for l in lv]
    domain = cv2.erode(wat.astype(np.uint8), ell(41)).astype(bool)
    domain &= (np.hypot(xx - CURL[0], (yy - CURL[1]) * 1.1) < 330)
    domain = keep_big(domain, 20000)
    vx, vy = orientation_field(orig_lines, wat, sig=40)
    sl = streamlines(domain, vx, vy, lambda x, y: 70.0, step=3, min_len=300)
    lines_d = "".join(smooth_path(p, 20) for p in sl)
    print("icon streamlines:", len(sl))
    s = svg(bands, cols, lines_d, 11, 0.55, "", trace(f, turd=500, alpha=1.2, blur=3), 18,
            "Ryujin icon")
    open(f"{OUT}/ryujin_icon.svg", "w").write(s)

if __name__ == "__main__":
    full()
    icon()
    print("viewBox", VB)
