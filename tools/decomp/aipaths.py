#!/usr/bin/env python3
"""The AI's paths (Media/AI/Tracks). A track is a centre line with a point every 2 m; a path is one number a point, chi:
how far across, in units of the point's own `normal` vector.

  aipaths.py list                                  the tracks
  aipaths.py show <track>                          what a track has: its lines and how fast each should be
  aipaths.py export <track> <out.csv>              each point: x y z of the driving line, of the left and the right edge, chi
  aipaths.py make <track> <mod folder>             a new line, as straight as the road allows
  aipaths.py adopt <track> <line.csv> <mod folder> [middle.csv]
                                                   a line from elsewhere: x,y,z a row (or x,z), any origin, turn, scale and
                                                   direction; a first row of names is fine. The same corners must be there.
                                                   With the other game's middle of the road, going the same way, it fits exactly
make and adopt write <mod folder>/game/Media/AI/Tracks/<track>.geo. Put the mod folder in Documents/fm2/mods: the game's own
files stay as they are. chi 0 is the middle, +1 the road's left edge and -1 its right one.
As a module: Track(name) with .centre .normal .left .right .optimal .segments .lines(file); make, adopt, save"""
import math, os, sys
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, HERE)
import mlp
AI = os.environ.get('FM2_AI', os.path.join(HERE, '../../../FM2-ReGPU/game/Media/AI/Tracks'))
class Track:
    def __init__(self, name, where=AI):
        self.name, self.where = name, where
        g = self.geo = mlp.read(os.path.join(where, name + '.geo')); s = self.seg = mlp.read(os.path.join(where, name + '.seg'))
        self.n = g['iLength'][3][0]
        self.centre = list(zip(*(g['fWaypoint' + a][3] for a in 'XZY'))); self.normal = list(zip(*(g['fNormal' + a][3] for a in 'XZY'))) # (in the files Z is up; here y, as in the game)
        self.left, self.right, self.optimal = (g[k][3] for k in ('fLeftWallChi', 'fRightWallChi', 'fChiOptimal'))
        self.kerbs = g['fLeftCurbChi'][3], g['fRightCurbChi'][3]
        self.segments = list(zip(*(s[k][3] for k in ('iStart', 'iApex', 'iEnd', 'iLength', 'fPeakCurvature', 'iTurnType'))))
    def point(self, i, chi): return tuple(c + n * chi for c, n in zip(self.centre[i % self.n], self.normal[i % self.n]))
    def curvature(self, chi, i, reach=7):
        (ax, _, az), (bx, _, bz), (cx, _, cz) = (self.point(i + k, chi[(i + k) % self.n]) for k in (-reach, 0, reach))
        a, b, c = math.dist((ax, az), (bx, bz)), math.dist((bx, bz), (cx, cz)), math.dist((ax, az), (cx, cz))
        return 2 * ((bx - ax) * (cz - bz) - (bz - az) * (cx - bx)) / (a * b * c) if a * b * c else 0.0
    def length(self, chi): return sum(math.dist(self.point(i, chi[i]), self.point(i + 1, chi[(i + 1) % self.n])) for i in range(self.n))
    def time(self, chi, grip=11.0, brakes=11.0, pulls=4.0, top=70.0):
        """a lap at a grip (m/s^2), worked out as the AI plans its speed: bends first, then braking back and pulling on"""
        k = [abs(self.curvature(chi, i)) for i in range(self.n)]; v = [min(top, math.sqrt(grip / x)) if x > 1e-6 else top for x in k]
        d = [math.dist(self.point(i, chi[i]), self.point(i + 1, chi[(i + 1) % self.n])) for i in range(self.n)]
        left = lambda i, u: math.sqrt(max(0.0, 1 - (u * u * k[i] / grip) ** 2))
        for i in range(2 * self.n - 1, -1, -1): i %= self.n; u = v[(i + 1) % self.n]; v[i] = min(v[i], math.sqrt(u * u + 2 * brakes * left((i + 1) % self.n, u) * d[i]))
        for i in range(2 * self.n): i %= self.n; u = v[i]; j = (i + 1) % self.n; v[j] = min(v[j], math.sqrt(u * u + 2 * pulls * left(i, u) * d[i]))
        return sum(x / max(0.5 * (v[i] + v[(i + 1) % self.n]), 0.1) for i, x in enumerate(d)), v
    # ---- line files: a segment's pins (the point, counted from its start), then chi at each, then its slope a point
    def lines(self, path):
        d = mlp.read(path); out = []
        for c in range(1, d['m_iColumns'][3][0] + 1):
            I, F = d[f'line_int_{c}'][3], d[f'line_float_{c}'][3]; i = j = 0; chi = [0.0] * self.n
            for start, *_ in self.segments:
                k = I[i]; x, y, m = I[i + 1:i + 1 + k], F[j:j + k], F[j + k:j + 2 * k]; i += 1 + k; j += 2 * k
                for a in range(k - 1):
                    h = x[a + 1] - x[a]
                    for q in range(x[a], x[a + 1] + 1):
                        t = (q - x[a]) / h
                        chi[(start + q) % self.n] = (2*t**3 - 3*t*t + 1) * y[a] + (t**3 - 2*t*t + t) * h * m[a] + (3*t*t - 2*t**3) * y[a+1] + (t**3 - t*t) * h * m[a+1]
            out.append(chi)
        return out
def curve(xs, ys, n):
    """a smooth closed curve through values at some points of n (Catmull-Rom)"""
    k = len(xs); out = [0.0] * n
    for a in range(k):
        x0, x1, x2, x3 = (xs[(a + d) % k] + n * ((a + d) // k) for d in (-1, 0, 1, 2)); y0, y1, y2, y3 = (ys[(a + d) % k] for d in (-1, 0, 1, 2))
        h = x2 - x1; m1, m2 = (y2 - y0) / (x2 - x0) * h, (y3 - y1) / (x3 - x1) * h
        for q in range(h):
            t = q / h; out[(x1 + q) % n] = (2*t**3 - 3*t*t + 1) * y1 + (t**3 - 2*t*t + t) * m1 + (3*t*t - 2*t**3) * y2 + (t**3 - t*t) * m2
    return out
WALL = 2.25 # m from the middle of the car: what most of the game's own lines leave where they come closest (none less than 1.4)
def bounds(t, margin):
    """how far left and right a car may go: so many m from the road's edge, and WALL m from a wall"""
    lo, hi = [], []
    for i in range(t.n):
        w = math.dist((0, 0, 0), t.normal[i]); hi.append(min(1.0 - margin / w, t.left[i] - WALL / w)); lo.append(max(-1.0 + margin / w, t.right[i] + WALL / w))
        if lo[-1] > hi[-1]: lo[-1] = hi[-1] = (lo[-1] + hi[-1]) / 2
    return lo, hi
def make(t, margin=1.0, step=5):
    """the line that bends least: of a point each 10 m, moved across the road until the bends are as even as they get"""
    xs = list(range(0, t.n - step // 2, step)); k = len(xs); lo, hi = bounds(t, margin)
    lo, hi = ([f(b[(x + d) % t.n] for d in range(-step, step + 1)) for x in xs] for f, b in ((max, lo), (min, hi)))
    c = [t.centre[x] for x in xs]; n = [t.normal[x] for x in xs]; chi = [0.0] * k; P = [list(p) for p in c]
    h = [math.dist(c[i], c[(i + 1) % k]) for i in range(k)]
    # sum of |bend at i|^2, bend = (P[i+1]-P[i])/h[i] - (P[i]-P[i-1])/h[i-1]; each chi in turn to its best, over and over
    for sweep in range(6000):
        most = 0.0
        for i in range(k):
            num = den = 0.0
            for j, w in ((i - 1, 1 / h[i - 1]), (i, -1 / h[i] - 1 / h[i - 1]), ((i + 1) % k, 1 / h[i])):
                a, b = P[(j + 1) % k], P[j - 1]; q = P[j]
                for x in (0, 2):
                    bend = (a[x] - q[x]) / h[j] - (q[x] - b[x]) / h[j - 1]; num += bend * w * n[i][x]; den += (w * n[i][x]) ** 2
            new = min(max(chi[i] - 1.6 * num / den, lo[i]), hi[i]) if den else 0.0
            most = max(most, abs(new - chi[i])); chi[i] = new
            for x in (0, 1, 2): P[i][x] = c[i][x] + n[i][x] * new
        if most < 1e-5: break
    lo, hi = bounds(t, margin * 0.6); return [min(max(v, a), b) for v, a, b in zip(curve(xs, chi, t.n), lo, hi)]
def table(path):
    rows = []
    for l in open(path):
        try: rows.append([float(v) for v in l.replace(';', ',').replace('\t', ',').split(',') if v.strip()])
        except ValueError: pass
    rows = [r for r in rows if len(r) > 1]; return [(r[0], r[2] if len(r) > 2 else r[1]) for r in rows]
def even(points, k):
    """k points at even distances round a closed line"""
    p = [q for i, q in enumerate(points) if math.dist(q, points[i - 1]) > 1e-6]; d = [0.0]
    for i in range(len(p)): d.append(d[-1] + math.dist(p[i], p[(i + 1) % len(p)]))
    out, i = [], 0
    for q in range(k):
        s = d[-1] * q / k
        while d[i + 1] < s: i += 1
        f = (s - d[i]) / (d[i + 1] - d[i]); a, b = p[i], p[(i + 1) % len(p)]; out.append((a[0] + (b[0] - a[0]) * f, a[1] + (b[1] - a[1]) * f))
    return out, d[-1]
def fit(a, b):
    """the turn, scale and shift that bring the points a closest to b, and how far off they stay (as complex numbers)"""
    ma, mb = sum(a) / len(a), sum(b) / len(b); s = sum((q - mb) * (p - ma).conjugate() for p, q in zip(a, b)) / sum(abs(p - ma) ** 2 for p in a)
    return s, mb - s * ma, math.sqrt(sum(abs(s * p + mb - s * ma - q) ** 2 for p, q in zip(a, b)) / len(a))
def adopt(t, points, margin=0.2, middle=None):
    """another game's line laid over this track: first the whole by shape, then stretch by stretch, then each point across the road"""
    guide = middle or points; k = 256; mid, _ = even([(p[0], p[2]) for p in t.centre], k); B = [complex(*p) for p in mid]; best = None
    for flip in (False, True):
        for back in (False, True):
            p = [(-x, z) if flip else (x, z) for x, z in guide]; p = p[::-1] if back else p; A = [complex(*q) for q in even(p, k)[0]]
            for turn in range(0, k, 2):
                r = fit(A[turn:] + A[:turn], B)
                if best is None or r[2] < best[0][2]: best = (r, flip, back, p)
    (s, o, off), flip, back, p = best; fine = 4 * t.n; line = [s * complex(*q) + o for q in even(p, fine)[0]]; centre = [complex(c[0], c[2]) for c in t.centre]
    near = lambda c, P: min(range(len(P)), key=lambda i: abs(P[i] - c))
    own = centre if middle else [complex(q[0], q[2]) for q in (t.point(i, t.optimal[i]) for i in range(t.n))]
    for _ in range(25): # closer: each point of the line to the nearest of the game's own racing line, which cuts the corners as it does
        pick = line[::16]; to = [own[near(q, own)] for q in pick]; s2, o2, off = fit(pick, to); line = [s2 * q + o2 for q in line]; s, o = s * s2, s2 * o + o2
    if middle: # the fit is the middle's: now the line itself, the same way
        p = [(-x, z) if flip else (x, z) for x, z in points]; line = [s * complex(*q) + o for q in even(p[::-1] if back else p, fine)[0]]
    chi, lost, at = [], 0, near(centre[0], line)
    for i in range(t.n): # where the line crosses the road's own cross-section there
        c, n = centre[i], complex(t.normal[i][0], t.normal[i][2]); hit = None
        for d in range(-60, 61):
            a, b = line[(at + d) % fine], line[(at + d + 1) % fine]; e = b - a; w = (n.conjugate() * e).imag
            if abs(w) < 1e-12: continue
            f = ((c - a).conjugate() * n).imag / (e.conjugate() * n).imag
            if 0 <= f < 1:
                v = ((a + e * f - c) * n.conjugate()).real / abs(n) ** 2
                if abs(v) < 3 and (hit is None or abs(v) < abs(hit[0])): hit = (v, d)
        if hit: chi.append(hit[0]); at = (at + hit[1]) % fine
        else: lost += 1; chi.append(None); at = (at + 4) % fine
    off = math.sqrt(sum(min(abs(q - c) for c in centre) ** 2 for q in line[::16]) / len(line[::16]))
    known = [i for i, v in enumerate(chi) if v is not None]
    for i, v in enumerate(chi):
        if v is None: chi[i] = chi[min(known, key=lambda q: min(abs(q - i), t.n - abs(q - i)))]
    lo, hi = bounds(t, margin); out = [min(max(sum(chi[(i + d) % t.n] for d in range(-3, 4)) / 7, lo[i]), hi[i]) for i in range(t.n)]
    held = sum(not lo[i] - .05 <= chi[i] <= hi[i] + .05 for i in range(t.n))
    return out, dict(scale=abs(s), turned=math.degrees(math.atan2(s.imag, s.real)), mirrored=flip, reversed=back, off=off, lost=lost, held=held)
def save(t, chi, mod):
    g = dict(t.geo); g['fChiOptimal'] = ('float', t.n, 1, chi); p = os.path.join(mod, 'game', 'Media', 'AI', 'Tracks'); os.makedirs(p, exist_ok=True)
    mlp.write(os.path.join(p, t.name + '.geo'), g); print('wrote', os.path.join(p, t.name + '.geo')); new = Track(t.name, p) if os.path.exists(os.path.join(p, t.name + '.seg')) else None
def report(t, chi, what):
    a, b = t.time(t.optimal)[0], t.time(chi)[0]; print(f'{what}: {t.length(chi):.0f} m, a lap by the AI\'s own sum {b:.2f} s; the game\'s line {t.length(t.optimal):.0f} m, {a:.2f} s')
def corr(a, b):
    ma, mb = sum(a) / len(a), sum(b) / len(b); s = math.sqrt(sum((x - ma) ** 2 for x in a) * sum((y - mb) ** 2 for y in b)); return sum((x - ma) * (y - mb) for x, y in zip(a, b)) / s if s else 0.0
def show(name):
    t = Track(name); w = [math.dist((0, 0, 0), n) for n in t.normal]
    print(f'{name}: {t.n} points, {2 * t.n} m; half the road {min(w):.1f}-{max(w):.1f} m; {len(t.segments)} segments')
    sets = [('middle', [0.0] * t.n), ('optimal', t.optimal)]
    for f in [f'Level{i}/{name}.bin' for i in (1, 2, 3)] + [name + '.irt']:
        p = os.path.join(t.where, f)
        if os.path.exists(p): sets += [(f'{f.split("/")[0] if "/" in f else "irt"} {i + 1}', [a + b for a, b in zip(c, t.optimal)]) for i, c in enumerate(t.lines(p))]
    for n, c in sets: print(f'  {n:16} chi {min(c):+.2f}..{max(c):+.2f}  {t.length(c):7.0f} m  lap {t.time(c)[0]:6.2f} s  with optimal {corr(c, t.optimal):+.2f}')
if __name__ == '__main__':
    v = sys.argv[1:]
    if v[:1] == ['list']: print(' '.join(sorted(f[:-4] for f in os.listdir(AI) if f.endswith('.geo'))))
    elif v[:1] == ['show'] and len(v) > 1: [show(n) for n in v[1:]]
    elif v[:1] == ['export'] and len(v) == 3:
        t = Track(v[1])
        with open(v[2], 'w') as f:
            f.write('x,y,z,leftx,lefty,leftz,rightx,righty,rightz,chi\n')
            for i in range(t.n): f.write(','.join('%.4f' % q for q in (*t.point(i, t.optimal[i]), *t.point(i, 1.0), *t.point(i, -1.0), t.optimal[i])) + '\n')
        print(t.n, 'points in', v[2])
    elif v[:1] == ['make'] and len(v) == 3: t = Track(v[1]); chi = make(t); report(t, chi, 'new line'); save(t, chi, v[2])
    elif v[:1] == ['adopt'] and len(v) in (4, 5):
        t = Track(v[1]); chi, how = adopt(t, table(v[2]), middle=table(v[4]) if len(v) == 5 else None); print('laid over the track:', ', '.join(f'{k} {x:.3f}' if isinstance(x, float) else f'{k} {x}' for k, x in how.items()))
        if how['off'] > 6 or how['lost'] > t.n / 20: sys.exit('This is not the same track, or one that differs too much: nothing written')
        report(t, chi, 'adopted line'); save(t, chi, v[3])
    else: sys.exit(__doc__)
