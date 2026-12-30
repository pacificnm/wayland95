#!/usr/bin/env python3
"""Fits a skin's icons to whole pixels: icons/NAME.svg -> icons/16/NAME.svg,
icons/20/NAME.svg and icons/24/NAME.svg

    python3 tests/fiticons.py skins/solaris-11 [NAME...]

The drawings are on a 24 grid. Drawn at 16 pixels their lines are two thirds
of a pixel wide and lie between pixels: a blur; at 20 and 24 many lie between
them too. This makes a version of each on a grid of that size (for 16 and 20 of
icons/small/NAME.svg, where there is one) as font hinting does with
letters: lines get whole widths, the straight edges and the ends of the curves
go to whole pixels, and everything between moves along with them.

An icon that is better drawn by hand has <!-- by hand --> in its file, and
is left alone. tests/skinicons.py checks that none is missing or out of date."""
import glob, math, os, re, sys
import xml.etree.ElementTree as ET

NS = "{http://www.w3.org/2000/svg}"
SIZES = (16, 20, 24)
# drawn in other sizes: marks on buttons, badges over a corner, cards
OTHER_SIZES = ("mark-", "badge-", "shortcut", "vpn-badge", "suit-", "card-")
ET.register_namespace("", NS[1:-1])


def mul(a, b):
    return (a[0]*b[0]+a[2]*b[1], a[1]*b[0]+a[3]*b[1], a[0]*b[2]+a[2]*b[3], a[1]*b[2]+a[3]*b[3],
            a[0]*b[4]+a[2]*b[5]+a[4], a[1]*b[4]+a[3]*b[5]+a[5])


def matrix(text):
    m = (1, 0, 0, 1, 0, 0)
    for name, args in re.findall(r"(\w+)\(([^)]*)\)", text or ""):
        v = [float(x) for x in re.split(r"[ ,]+", args.strip())]
        if name == "translate":
            m = mul(m, (1, 0, 0, 1, v[0], v[1] if len(v) > 1 else 0))
        elif name == "scale":
            m = mul(m, (v[0], 0, 0, v[-1], 0, 0))
        elif name == "rotate":
            c, s = math.cos(math.radians(v[0])), math.sin(math.radians(v[0]))
            x, y = (v[1], v[2]) if len(v) > 2 else (0, 0)
            m = mul(m, mul((1, 0, 0, 1, x, y), mul((c, s, -s, c, 0, 0), (1, 0, 0, 1, -x, -y))))
        else:
            raise ValueError(name)
    return m


def arc(p, rx, ry, turn, large, sweep, q):
    """an SVG arc as cubic curves, split where it is highest, lowest, ..."""
    if p == q or not rx or not ry:
        return [("L", q)]
    assert not turn or rx == ry, "a turned ellipse"
    dx, dy = (p[0]-q[0])/2, (p[1]-q[1])/2
    k = dx*dx/rx/rx + dy*dy/ry/ry
    if k > 1:
        rx, ry = rx*math.sqrt(k), ry*math.sqrt(k)
    n = max(0, (rx*rx*ry*ry - rx*rx*dy*dy - ry*ry*dx*dx) / (rx*rx*dy*dy + ry*ry*dx*dx))
    f = math.sqrt(n) * (-1 if large == sweep else 1)
    cx, cy = f*rx*dy/ry, -f*ry*dx/rx
    a = math.atan2((dy-cy)/ry, (dx-cx)/rx)
    b = math.atan2((-dy-cy)/ry, (-dx-cx)/rx)
    cx, cy = cx+(p[0]+q[0])/2, cy+(p[1]+q[1])/2
    if sweep and b <= a + 1e-9:
        b += 2*math.pi
    if not sweep and b >= a - 1e-9:
        b -= 2*math.pi
    lo, hi = min(a, b), max(a, b)
    stops = [lo] + [i*math.pi/2 for i in range(-8, 13) if lo+0.05 < i*math.pi/2 < hi-0.05] + [hi]
    if b < a:
        stops.reverse()
    out = []
    for s, e in zip(stops, stops[1:]):
        t = 4/3*math.tan((e-s)/4)
        at = lambda u: (cx+rx*math.cos(u), cy+ry*math.sin(u))
        A, B = at(s), at(e)
        out.append(("C", (A[0]-t*rx*math.sin(s), A[1]+t*ry*math.cos(s)),
                    (B[0]+t*rx*math.sin(e), B[1]-t*ry*math.cos(e)), B))
    out[-1] = out[-1][:3] + (q,)
    return out


def parse(d):
    """a path as absolute M, L, C and Z"""
    tokens = re.findall(r"[a-zA-Z]|-?(?:\d+\.?\d*|\.\d+)(?:e-?\d+)?", d)
    # (an arc's two flags may be written together with what follows)
    i, out, p, start, last, cmd = 0, [], (0, 0), (0, 0), None, ""

    def num():
        nonlocal i
        i += 1
        return float(tokens[i-1])

    def flag():
        nonlocal i
        t = tokens[i]
        if len(t) > 1 and t[0] in "01" and t not in ("0.0", "1.0"):
            tokens[i] = t[1:]
            return int(t[0])
        i += 1
        return int(float(t))
    while i < len(tokens):
        if tokens[i].isalpha():
            cmd = tokens[i]
            i += 1
        rel, c = cmd.islower(), cmd.upper()
        o = p if rel else (0, 0)
        pt = lambda: (o[0]+num(), o[1]+num())
        control = None
        if c == "Z":
            out.append(("Z",)); p = start
        elif c == "M":
            p = start = pt(); out.append(("M", p)); cmd = "l" if rel else "L"
        elif c == "L":
            p = pt(); out.append(("L", p))
        elif c == "H":
            p = (o[0]+num(), p[1]); out.append(("L", p))
        elif c == "V":
            p = (p[0], o[1]+num()); out.append(("L", p))
        elif c in "CS":
            a = pt() if c == "C" else ((2*p[0]-last[1][0], 2*p[1]-last[1][1]) if last and last[0] == "C" else p)
            b = pt(); q = pt(); out.append(("C", a, b, q)); control = ("C", b); p = q
        elif c in "QT":
            a = pt() if c == "Q" else ((2*p[0]-last[1][0], 2*p[1]-last[1][1]) if last and last[0] == "Q" else p)
            q = pt()
            out.append(("C", (p[0]+2/3*(a[0]-p[0]), p[1]+2/3*(a[1]-p[1])), (q[0]+2/3*(a[0]-q[0]), q[1]+2/3*(a[1]-q[1])), q))
            control = ("Q", a); p = q
        elif c == "A":
            rx, ry, turn, large, sweep = num(), num(), num(), flag(), flag()
            q = pt(); out += arc(p, rx, ry, turn, large, sweep, q); p = q
        else:
            raise ValueError(cmd)
        last = control
    return out


def edges(path):
    """what should lie on pixels: [(axis, where, how much it matters)]"""
    out, p, start = [], None, None
    for c in path:
        q = start if c[0] == "Z" else c[-1]
        if c[0] == "M":
            start = q
        elif c[0] in "LZ":
            for axis in (0, 1):
                if abs(p[axis]-q[axis]) < 0.06 and abs(p[1-axis]-q[1-axis]) >= 1.4:
                    out.append((axis, (p[axis]+q[axis])/2, abs(p[1-axis]-q[1-axis])))
        else:
            size = max(abs(p[0]-q[0]), abs(p[1]-q[1]))
            for end, ctl in ((p, c[1]), (q, c[2])):
                for axis in (0, 1):
                    if abs(end[axis]-ctl[axis]) < 0.03 and abs(end[1-axis]-ctl[1-axis]) > 0.4 and size >= 0.9:
                        out.append((axis, end[axis], min(size, 4)*0.5))
        p = q
    return out


def fit(keys, grid):
    S = grid / 24
    """[(where, phase, weight)] -> [(where, new place)]"""
    merged = []
    for u, phase, w in sorted(keys):
        if merged and u - merged[-1][0] < 0.3*S:
            m = merged[-1]
            m[1][phase] = m[1].get(phase, 0) + w
            m[0] = (m[0]*m[2] + u*w) / (m[2]+w)
            m[2] += w
        else:
            merged.append([u, {phase: w}, w])
    keys = [(u, max(ph, key=ph.get), w) for u, ph, w in merged]
    for strict in (1, 0.5, 0):
        rows = []
        for i, (u, phase, w) in enumerate(keys):
            row = {}
            for t in [n+phase for n in range(grid+1) if abs(n+phase-u) < (0.8 if i in (0, len(keys)-1) else 1.6) and n+phase <= grid-phase]:
                own = min(w, 20)*(t-u)**2
                if not i:
                    row[t] = (own, None)
                    continue
                gap = u - keys[i-1][0]
                least = strict*(2 if gap >= 1.4 else 1 if gap >= 0.55 else 0)
                best = min(((c + 6*((t-s)-gap)**2, s) for s, (c, _) in rows[-1].items() if t-s >= least), default=None)
                if best:
                    row[t] = (own+best[0], best[1])
            if not row:
                break
            rows.append(row)
        else:
            if not rows:
                return []
            t = min(rows[-1], key=lambda x: rows[-1][x][0])
            out = []
            for (u, _, _), row in zip(reversed(keys), reversed(rows)):
                out.append((u, t)); t = row[t][1]
            return out[::-1]
    return [(u, u) for u, _, _ in keys]


def warp(pairs, u, grid):
    pairs = ([(0, 0)] if not pairs or pairs[0][0] > 1 else []) + pairs + ([(grid, grid)] if not pairs or pairs[-1][0] < grid-1 else [])
    if u <= pairs[0][0]:
        return pairs[0][1] + u - pairs[0][0]
    for (a, x), (b, y) in zip(pairs, pairs[1:]):
        if u <= b:
            return x + (u-a)*(y-x)/(b-a) if b > a else y
    return pairs[-1][1] + u - pairs[-1][0]


def number(v):
    return ("%.2f" % v).rstrip("0").rstrip(".").replace("-0.", "-.") if abs(v) >= 0.005 else "0"


def source(path, grid):
    """the drawing for small sizes, if there is one"""
    small = os.path.join(os.path.dirname(path), "small", os.path.basename(path))
    return small if grid <= 20 and os.path.exists(small) else path


def fitted(text, grid):
    S = grid / 24
    root = ET.fromstring(text)
    if root.get("viewBox") != "0 0 24 24":
        return None
    shapes = []

    def walk(e, m, width, stroke, fill, masked):
        tag = e.tag.replace(NS, "")
        m = mul(m, matrix(e.attrib.pop("transform", None)))
        width = float(e.get("stroke-width", width))
        stroke, fill = e.get("stroke", stroke), e.get("fill", fill)
        if tag == "linearGradient" or tag == "stop":
            return
        if tag == "mask":
            masked = True
            for a in ("x", "y", "width", "height"):
                if e.get(a):
                    e.set(a, number(float(e.get(a))*S))
        if tag == "rect":
            x, y, w, h = (float(e.attrib.pop(a, 0)) for a in ("x", "y", "width", "height"))
            assert not e.get("rx")
            e.tag = NS + "path"
            e.set("d", "M%g %gh%gv%gh%gz" % (x, y, w, h, -w))
            tag = "path"
        if tag == "path":
            at = lambda p: ((m[0]*p[0]+m[2]*p[1]+m[4])*S, (m[1]*p[0]+m[3]*p[1]+m[5])*S)
            path = [(c[0],) + tuple(at(p) for p in c[1:]) for c in parse(e.get("d"))]
            wide = width * math.sqrt(abs(m[0]*m[3]-m[1]*m[2])) * S if stroke != "none" else 0
            shapes.append((e, path, wide, fill != "none", masked))
        for child in e:
            walk(child, m, width, stroke, fill, masked)
    walk(root, (1, 0, 0, 1, 0, 0), 1, "none", "black", False)

    keys = ([], [])
    for e, path, wide, filled, masked in shapes:
        # (a slanted line can't lie on pixels: it keeps its width)
        level = filled or edges(path)
        # nor is one a little wider than whole pixels made thinner: that's weight, not blur
        whole = max(1, round(wide)) if wide else 0
        if wide and (not level or 0 < wide - whole < 0.35):
            whole = round(max(1, wide), 2)
        phase = 0.5 if round(whole) % 2 else 0
        for axis, u, weight in edges(path):
            if 0.05 < u < grid-0.05:
                keys[axis].append((u, phase, weight * (0.4 if masked else 1)))
        if wide:
            e.set("stroke-width", str(whole))
            if wide < 0.6 and not masked: # a fine detail stays a faint one
                e.set("stroke-opacity", number(wide))
    fits = [fit(k, grid) for k in keys]
    for e, path, *_ in shapes:
        e.set("d", "".join(c[0] + " ".join(number(warp(fits[0], p[0], grid)) + " " + number(warp(fits[1], p[1], grid)) for p in c[1:]) for c in path))
    root.set("viewBox", "0 0 %d %d" % (grid, grid))
    root.attrib.pop("stroke-width", None)
    return ET.tostring(root, encoding="unicode").strip() + "\n"


if __name__ == "__main__":
    icons = os.path.join(sys.argv[1], "icons")
    for grid, path in ((g, p) for g in SIZES for p in sorted(glob.glob(os.path.join(icons, "*.svg")))):
        os.makedirs(os.path.join(icons, str(grid)), exist_ok=True)
        name = os.path.basename(path)
        if name.startswith(OTHER_SIZES) or sys.argv[2:] and name[:-4] not in sys.argv[2:]:
            continue
        out = os.path.join(icons, str(grid), name)
        if os.path.exists(out) and "by hand" in open(out, encoding="utf-8").read():
            continue
        try:
            text = fitted(open(source(path, grid), encoding="utf-8").read(), grid)
        except Exception as e:
            sys.exit("%s: %r" % (path, e))
        if text:
            open(out, "w", encoding="utf-8").write(text)
