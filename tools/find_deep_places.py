"""Finds very deep places in the Mandelbrot set, for src/modules/mandelbrot/places.

Nothing here is used by the app or the tests. It works with long decimal numbers (Python's own), finds
the centres of small copies of the set by Newton's method, and writes scene files whose view has its
centre written out in digits ("deep"), which the app reads. Draw them to look them over:

    UnbridledChaos.exe --render found-3-2.json --out found-3-2.png --size 960x540

Two ways of looking:

    python find_deep_places.py copies TAG X Y PERIOD ANGLE FAR LEVELS
        From the small copy of period PERIOD near (X, Y), finds a smaller copy beside it, then one
        beside that, and so on: each a few thousand times smaller than the last. Good down to about
        1e-50; the periods (and so the iterations a picture needs) grow at every level.
        Example: copies a -0.7436438870371587 0.1318259042053119 39 2.2 6 12

    python find_deep_places.py loop TAG X Y BEFORE PERIOD ANGLE DEPTH [DEPTH ...]
        Near (X, Y) there must be a point whose path, after BEFORE steps, repeats every PERIOD steps
        (the middle of a spiral, say). The picture round such a point repeats at every depth, and the
        small copies beside it have short periods however deep. For each DEPTH (a count of decimal
        places) finds a small copy about that far from the point.
        Example: loop m -0.77568377 0.13646737 23 2 0.5 30 100 140
        Each DEPTH also gets TAG-DEPTH-spiral.json, a view of the looping point itself that far
        down: quick to draw at any depth (colour stretch about 0.15 suits it).

Scenes are written to the current folder as TAG-*.json, a few framings of each copy. A copy found
DEPTH places from a looping point is about 2 x DEPTH places small, and a picture of it needs far more
iterations than Automatic gives: set "iterations" in its scene by hand (a million for the copy 277
places down).
"""
import cmath
import json
import sys
from decimal import Decimal as D, getcontext
getcontext().prec = 360
def mul(a, b): return (a[0]*b[0]-a[1]*b[1], a[0]*b[1]+a[1]*b[0])
def add(a, b): return (a[0]+b[0], a[1]+b[1])
def sub(a, b): return (a[0]-b[0], a[1]-b[1])
def div(a, b):
    d = b[0]*b[0]+b[1]*b[1]
    return ((a[0]*b[0]+a[1]*b[1])/d, (a[1]*b[0]-a[0]*b[1])/d)
def mag(a): return (a[0]*a[0]+a[1]*a[1]).sqrt()
ONE = (D(1), D(0)); ZERO = (D(0), D(0))

def contains_origin(poly):
    inside = False
    n = len(poly)
    for i in range(n):
        x1, y1 = poly[i]; x2, y2 = poly[(i+1) % n]
        if (y1 > 0) != (y2 > 0):
            if x1 + (0 - y1) * (x2 - x1) / (y2 - y1) > 0: inside = not inside
    return inside

def box_period(c, r, most):
    corners = [add(c, (r*sx, r*sy)) for sx, sy in ((-1,-1),(1,-1),(1,1),(-1,1))]
    z = [ZERO]*4
    for n in range(1, most+1):
        z = [add(mul(z[i], z[i]), corners[i]) for i in range(4)]
        if contains_origin(z): return n
        if any(mag(w) > 1000 for w in z): return 0
    return 0

def size(c, p):
    l = ONE; b = ONE; z = ZERO
    for i in range(1, p):
        z = add(mul(z, z), c)
        l = mul((2*z[0], 2*z[1]), l)
        b = add(b, div(ONE, l))
    return div(ONE, mul(b, mul(l, l)))

def low_after(c, after, most):
    """The step past `after` at which z is closest to 0 before the point leaves (or `most` steps pass)."""
    z = ZERO; low = None; at = 0
    for n in range(1, most+1):
        z = add(mul(z, z), c)
        m = z[0]*z[0]+z[1]*z[1]
        if m > 16: break
        if n > after and (low is None or m < low): low = m; at = n
    return at

def newton(c, p):
    step = None
    for _ in range(60):
        z = ZERO; dz = ZERO
        for i in range(p):
            dz = add(mul((2*z[0], 2*z[1]), dz), ONE)
            z = add(mul(z, z), c)
        step = div(z, dz)
        c = sub(c, step)
        if mag(step) < D(10)**-(getcontext().prec - 15): return c
    return None

def safe_newton(c, p):
    try: return newton(c, p)
    except Exception: return None

VERBOSE = False
def dive(c, p0, direction, far, levels, most=20000, grid=7):
    out = []
    n = safe_newton(c, p0)
    s = size(n, p0); p = p0
    out.append((n, p, s))
    print('level 0 period', p, 'size %.3e' % mag(s), flush=True)
    for level in range(1, levels):
        # A grid of points beside the copy; each says which smaller copy it is nearest, and Newton finds it.
        best = None
        getcontext().prec = int(-mag(s).log10()) * 2 + 60 if mag(s) > D(10)**-150 else 360
        for attempt in range(14):
            reach = far * D(str(3.0 ** attempt))
            centre = add(n, mul(s, (D(direction.real)*reach, D(direction.imag)*reach)))
            half = mag(s) * reach * D('0.7')
            tried = set(); why = {}
            for gx in range(grid):
                for gy in range(grid):
                    start = add(centre, (half * D(2*gx - grid + 1) / grid, half * D(2*gy - grid + 1) / grid))
                    q = low_after(start, p, most)
                    if not q or q in tried:
                        why['left or seen'] = why.get('left or seen', 0) + 1
                        continue
                    tried.add(q)
                    got = safe_newton(start, q)
                    if got is None:
                        why['newton'] = why.get('newton', 0) + 1
                        continue
                    away = mag(sub(got, n))
                    if away < mag(s) * 3 or mag(sub(got, centre)) > half * 2:
                        why['elsewhere'] = why.get('elsewhere', 0) + 1
                        continue
                    if best is None or q < best[1]:
                        before = getcontext().prec
                        getcontext().prec = 360
                        try:
                            exact = newton(got, q)
                            if exact is not None: best = (exact, q, size(exact, q))
                        except Exception:
                            pass
                        getcontext().prec = before
            if best:
                far = max(reach / 3, D(6))
                break
            if VERBOSE: print('  attempt', attempt, why, sorted(tried)[:12])
        getcontext().prec = 360
        if not best: print('nothing found at level', level); break
        n, p, s = best
        out.append((n, p, s))
        print('level', level, 'period', p, 'size %.3e' % mag(s), 'reach %.0f' % reach, flush=True)
        if mag(s) < D(10)**-290: break
    return out

def scene(name, centre, height, iterations=0, palette='Dusk', stretch=1, offset=0):
    digits = int(-height.log10()) + 30
    q = D(10)**-digits
    return {"name": name, "module": "mandelbrot",
            "view": {"x": float(centre[0]), "y": float(centre[1]), "height": float(height),
                     "deep": {"x": format(centre[0].quantize(q), 'f'), "y": format(centre[1].quantize(q), 'f')}},
            "params": {"iterations": iterations},
            "colour": {"palette": palette, "offset": offset, "stretch": stretch, "smoothness": 1, "cycle": 0}}


def loop_point(c, before, period):
    """Newton's method for the c whose path, after `before` steps, repeats every `period` steps."""
    for _ in range(200):
        z = ZERO; dz = ZERO; za = dza = None
        for i in range(before + period):
            dz = add(mul((2*z[0], 2*z[1]), dz), ONE)
            z = add(mul(z, z), c)
            if i + 1 == before: za, dza = z, dz
        step = div(sub(z, za), sub(dz, dza))
        c = sub(c, step)
        if mag(step) < D(10)**-345: return c
    return None

def find_near(centre, half, after, most, grid=9):
    best = None; tried = set()
    for gx in range(grid):
        for gy in range(grid):
            start = add(centre, (half * D(2*gx - grid + 1) / grid, half * D(2*gy - grid + 1) / grid))
            q = low_after(start, after, most)
            if not q or q in tried: continue
            tried.add(q)
            try:
                got = newton(start, q)
                if got is None or mag(sub(got, centre)) > half * 2: continue
                s = size(got, q)
            except Exception:
                continue
            if best is None or q < best[1]: best = (got, q, s)
    return best



def main_copies(argv):
    sys.argv = ['copies'] + argv[1:] + argv[:1]  # the tag goes last below
    start = (D(sys.argv[1]), D(sys.argv[2])); p0 = int(sys.argv[3])
    direction = cmath.rect(1.0, float(sys.argv[4])); far = D(sys.argv[5]); levels = int(sys.argv[6]); tag = sys.argv[7]
    found = dive(start, p0, direction, far, levels)
    for k, (n, p, s) in enumerate(found):
        if k == 0: continue
        outer = mag(sub(n, found[k-1][0])) * 2      # a view that just takes in the copy before
        inner = mag(s) * 4                           # and one filled by this copy
        for step in range(5):
            h = (outer.ln() * D(4 - step) / 4 + inner.ln() * D(step) / 4).exp()
            if h > D('1e-292'):
                json.dump(scene('%s %d %d' % (tag, k, step), n, h), open('%s-%d-%d.json' % (tag, k, step), 'w'), indent=2)
    json.dump([{'period': p, 'size': '%.3e' % mag(s), 'x': str(n[0]), 'y': str(n[1])} for n, p, s in found], open(tag + '-levels.json', 'w'), indent=1)


def main_loop(argv):
    sys.argv = ['loop'] + argv
    tag = sys.argv[1]
    start = (D(sys.argv[2]), D(sys.argv[3])); before = int(sys.argv[4]); period = int(sys.argv[5])
    m = loop_point(start, before, period)
    print('loop point moved %.2e from the start' % mag(sub(m, start)))
    print(' x', str(m[0])[:60]); print(' y', str(m[1])[:60])
    angle = float(sys.argv[6])
    for depth in sys.argv[7:]:
        eps = D(10) ** -int(depth)
        turn = cmath.rect(1.0, angle)
        centre = add(m, (eps * D(turn.real), eps * D(turn.imag)))
        json.dump(scene('%s spiral %s' % (tag, depth), m, eps * 4), open('%s-%s-spiral.json' % (tag, depth), 'w'), indent=2)
        found = find_near(centre, eps / 2, before + period, 60000)
        if not found: print('depth', depth, 'nothing found'); continue
        n, q, s = found
        print('depth', depth, 'period', q, 'size %.3e' % mag(s), 'away %.2e' % mag(sub(n, m)), flush=True)
        outer = eps * 3; inner = mag(s) * 4
        for step in range(6):
            h = (outer.ln() * D(5 - step) / 5 + inner.ln() * D(step) / 5).exp()
            if h > D('1e-292'):
                json.dump(scene('%s %s %d' % (tag, depth, step), n, h), open('%s-%s-%d.json' % (tag, depth, step), 'w'), indent=2)


if __name__ == '__main__':
    if len(sys.argv) < 3 or sys.argv[1] not in ('copies', 'loop'):
        print(__doc__)
        sys.exit(1)
    (main_copies if sys.argv[1] == 'copies' else main_loop)(sys.argv[2:])
