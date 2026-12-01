// Canonical forms of short games. Dyadic numbers are exact in binary floating
// point at the sizes used here.

export interface Wall {
  readonly pts: readonly (readonly [number, number])[]; // (temperature, value)
  readonly slope: number;
}
export interface Thermograph {
  readonly left: Wall;
  readonly right: Wall;
  readonly mean: number;
  readonly temperature: number;
}
interface Opts {
  readonly l: readonly number[];
  readonly r: readonly number[];
}

const sorted = (v: Iterable<number>): number[] => [...new Set(v)].sort((x, y) => x - y);

export function wallAt(w: Wall, t: number): number {
  const last = w.pts[w.pts.length - 1]!;
  if (t >= last[0]) return last[1] + w.slope * (t - last[0]);
  let i = 1;
  while (w.pts[i]![0] < t) i++;
  const a = w.pts[i - 1]!, b = w.pts[i]!;
  return a[0] === t ? a[1] : a[1] + ((b[1] - a[1]) * (t - a[0])) / (b[0] - a[0]);
}

export class Pool {
  private games: Opts[] = [];
  private index = new Map<string, number>();
  private leMemo = new Map<string, boolean>();
  private addMemo = new Map<string, number>();
  private thermo = new Map<number, Thermograph>();
  private names = new Map<number, string>();
  private ints = new Map<number, number>();

  constructor() {
    this.intern({ l: [], r: [] });
    this.ints.set(0, 0);
  }
  private intern(o: Opts): number {
    const key = `${o.l.join(",")}|${o.r.join(",")}`;
    const known = this.index.get(key);
    if (known !== undefined) return known;
    this.games.push(o);
    this.index.set(key, this.games.length - 1);
    return this.games.length - 1;
  }
  left(g: number): readonly number[] {
    return this.games[g]!.l;
  }
  right(g: number): readonly number[] {
    return this.games[g]!.r;
  }
  le(a: number, b: number): boolean {
    if (a === b) return true;
    const key = `${a},${b}`, known = this.leMemo.get(key);
    if (known !== undefined) return known;
    const ok = !this.left(a).some((x) => this.le(b, x)) && !this.right(b).some((x) => this.le(x, a));
    this.leMemo.set(key, ok);
    return ok;
  }
  private tempLe(g: Opts, h: number): boolean {
    return !g.l.some((x) => this.le(h, x)) && !this.right(h).some((x) => this.leTemp(x, g));
  }
  private leTemp(h: number, g: Opts): boolean {
    return !this.left(h).some((x) => this.tempLe(g, x)) && !g.r.some((x) => this.le(x, h));
  }
  make(left: Iterable<number>, right: Iterable<number>): number {
    let l = sorted(left), r = sorted(right), again = true;
    while (again) {
      again = false;
      for (const g of l) {
        const via = this.right(g).find((x) => this.leTemp(x, { l, r }));
        if (via !== undefined) {
          l = sorted([...l.filter((x) => x !== g), ...this.left(via)]);
          again = true;
          break;
        }
      }
      if (again) continue;
      for (const g of r) {
        const via = this.left(g).find((x) => this.tempLe({ l, r }, x));
        if (via !== undefined) {
          r = sorted([...r.filter((x) => x !== g), ...this.right(via)]);
          again = true;
          break;
        }
      }
    }
    return this.intern({
      l: l.filter((a) => !l.some((b) => a !== b && this.le(a, b))),
      r: r.filter((a) => !r.some((b) => a !== b && this.le(b, a))),
    });
  }
  add(a: number, b: number): number {
    if (a === 0) return b;
    if (b === 0) return a;
    const key = a < b ? `${a},${b}` : `${b},${a}`, known = this.addMemo.get(key);
    if (known !== undefined) return known;
    const g = this.make(
      [...this.left(a).map((x) => this.add(x, b)), ...this.left(b).map((x) => this.add(a, x))],
      [...this.right(a).map((x) => this.add(x, b)), ...this.right(b).map((x) => this.add(a, x))],
    );
    this.addMemo.set(key, g);
    return g;
  }
  neg(a: number): number {
    return this.intern({ l: sorted(this.right(a).map((x) => this.neg(x))), r: sorted(this.left(a).map((x) => this.neg(x))) });
  }
  number(x: number): number {
    const known = this.ints.get(x);
    if (known !== undefined) return known;
    let g: number;
    if (Number.isInteger(x)) g = x > 0 ? this.intern({ l: [this.number(x - 1)], r: [] }) : this.intern({ l: [], r: [this.number(x + 1)] });
    else {
      let step = 0.5;
      while (!Number.isInteger(x / step)) step /= 2;
      g = this.intern({ l: [this.number(x - step)], r: [this.number(x + step)] });
    }
    this.ints.set(x, g);
    return g;
  }
  nimber(n: number): number {
    const o: number[] = [];
    for (let i = 0; i < n; i++) o.push(this.intern({ l: sorted(o), r: sorted(o) }));
    return this.intern({ l: sorted(o), r: sorted(o) });
  }
  up(n: number): number {
    const one = this.make([0], [this.nimber(1)]), unit = n < 0 ? this.neg(one) : one;
    let g = 0;
    for (let i = 0; i < Math.abs(n); i++) g = this.add(g, unit);
    return g;
  }
  outcome(a: number): "zero" | "left" | "right" | "fuzzy" {
    const l = this.le(0, a), r = this.le(a, 0);
    return l && r ? "zero" : l ? "left" : r ? "right" : "fuzzy";
  }
  asNumber(a: number): number | null {
    if (a === 0) return 0;
    const l = this.left(a), r = this.right(a);
    if (l.length > 1 || r.length > 1) return null;
    const x = l.length ? this.asNumber(l[0]!) : null, y = r.length ? this.asNumber(r[0]!) : null;
    if ((l.length && x === null) || (r.length && y === null)) return null;
    if (y === null) return x! + 1;
    if (x === null) return y - 1;
    return x < y ? (x + y) / 2 : null;
  }
  stops(a: number): { left: number; right: number } {
    const n = this.asNumber(a);
    if (n !== null) return { left: n, right: n };
    return {
      left: Math.max(...this.left(a).map((x) => this.stops(x).right)),
      right: Math.min(...this.right(a).map((x) => this.stops(x).left)),
    };
  }
  thermograph(a: number): Thermograph {
    const known = this.thermo.get(a);
    if (known) return known;
    const n = this.asNumber(a);
    let th: Thermograph;
    if (n !== null) {
      const w: Wall = { pts: [[0, n]], slope: 0 };
      let den = 1;
      while (!Number.isInteger(n * den)) den *= 2;
      th = { left: w, right: w, mean: n, temperature: -1 / den };
    } else {
      const left = this.left(a).map((x) => tilt(this.thermograph(x).right, -1)).reduce((u, v) => extreme(u, v, Math.max));
      const right = this.right(a).map((x) => tilt(this.thermograph(x).left, 1)).reduce((u, v) => extreme(u, v, Math.min));
      const temperature = knots(left, right).find((t) => wallAt(left, t) <= wallAt(right, t))!;
      const mean = wallAt(left, temperature);
      th = { left: cut(left, temperature, mean), right: cut(right, temperature, mean), mean, temperature };
    }
    this.thermo.set(a, th);
    return th;
  }
  name(a: number): string {
    const known = this.names.get(a);
    if (known !== undefined) return known;
    const n = this.asNumber(a);
    let s = n !== null ? fraction(n) : "";
    if (!s) {
      const st = this.stops(a);
      if (st.left === st.right) {
        const rest = this.add(a, this.number(-st.left)), pre = st.left === 0 ? "" : fraction(st.left);
        for (let u = 0; u <= 6 && !s; u++)
          for (const sg of [1, -1])
            for (let k = 0; k <= 4 && !s; k++)
              if (this.add(this.up(u * sg), this.nimber(k)) === rest)
                s = pre + (u ? (sg > 0 ? "^" : "v") + (u > 1 ? u : "") : "") + (k ? "*" + (k > 1 ? k : "") : "");
      }
    }
    if (!s && this.neg(a) === a && this.left(a).length === 1 && this.right(a).length === 1) {
      const inner = this.name(this.left(a)[0]!);
      s = /[{|]/.test(inner) ? `+-(${inner})` : `+-${inner}`;
    }
    s ||= `{${this.left(a).map((x) => this.name(x)).join(",")}|${this.right(a).map((x) => this.name(x)).join(",")}}`;
    this.names.set(a, s);
    return s;
  }
}

function fraction(x: number): string {
  let d = 1;
  while (!Number.isInteger(x * d)) d *= 2;
  return d === 1 ? `${x}` : `${x * d}/${d}`;
}
const tilt = (w: Wall, k: number): Wall => ({ pts: w.pts.map(([t, v]) => [t, v + k * t] as const), slope: w.slope + k });
function knots(a: Wall, b: Wall): number[] {
  const t = sorted([...a.pts, ...b.pts].map((p) => p[0])), more: number[] = [];
  t.forEach((x, i) => {
    const d0 = wallAt(a, x) - wallAt(b, x), nx = t[i + 1];
    if (nx !== undefined) {
      const d1 = wallAt(a, nx) - wallAt(b, nx);
      if (d0 * d1 < 0) more.push(x + ((nx - x) * d0) / (d0 - d1));
    } else if (d0 * (a.slope - b.slope) < 0) more.push(x - d0 / (a.slope - b.slope));
  });
  return sorted([...t, ...more]);
}
function extreme(a: Wall, b: Wall, pick: (x: number, y: number) => number): Wall {
  const pts = knots(a, b).map((t) => [t, pick(wallAt(a, t), wallAt(b, t))] as const);
  const last = pts[pts.length - 1]!;
  return { pts, slope: pick(wallAt(a, last[0] + 1), wallAt(b, last[0] + 1)) - last[1] };
}
const cut = (w: Wall, t: number, v: number): Wall => ({ pts: [...w.pts.filter((p) => p[0] < t), [t, v] as const], slope: 0 });

// --- Quickset: cut one of your stems; the shorter side withers. ------------
export interface Cut {
  readonly at: number;
  readonly keep: "before" | "after";
  readonly to: string;
}
export function cuts(s: string, left: boolean): Cut[] {
  const out: Cut[] = [];
  for (let i = 0; i < s.length; i++) {
    if (s[i] !== "N" && s[i] !== (left ? "L" : "R")) continue;
    const a = i, b = s.length - i - 1;
    if (a >= b) out.push({ at: i, keep: "before", to: s.slice(0, a) });
    if (b >= a) out.push({ at: i, keep: "after", to: s.slice(i + 1) });
  }
  return out;
}
export class Hedge {
  readonly pool = new Pool();
  private memo = new Map<string, number>();
  value(s: string): number {
    const known = this.memo.get(s);
    if (known !== undefined) return known;
    const g = this.pool.make(cuts(s, true).map((c) => this.value(c.to)), cuts(s, false).map((c) => this.value(c.to)));
    this.memo.set(s, g);
    return g;
  }
  sum(parts: readonly string[]): number {
    return parts.reduce((g, s) => this.pool.add(g, this.value(s)), 0);
  }
  /** A winning reply when one exists, otherwise the hottest strand's best cut. */
  reply(parts: readonly string[], left: boolean): { strand: number; cut: Cut; winning: boolean } | null {
    let fallback: { strand: number; cut: Cut; winning: boolean } | null = null, heat = -Infinity;
    for (let k = 0; k < parts.length; k++)
      for (const cut of cuts(parts[k]!, left)) {
        const g = this.sum([...parts.slice(0, k), cut.to, ...parts.slice(k + 1)]);
        if (left ? this.pool.le(0, g) : this.pool.le(g, 0)) return { strand: k, cut, winning: true };
        const st = this.pool.stops(g), h = left ? st.right : -st.left;
        if (h > heat) {
          heat = h;
          fallback = { strand: k, cut, winning: false };
        }
      }
    return fallback;
  }
}
