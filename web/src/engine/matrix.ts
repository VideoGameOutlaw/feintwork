// Exact equilibria of small bimatrix games.

const gcd = (a: bigint, b: bigint): bigint => {
  a = a < 0n ? -a : a;
  b = b < 0n ? -b : b;
  while (b) [a, b] = [b, a % b];
  return a;
};

export class Frac {
  readonly n: bigint;
  readonly d: bigint;
  constructor(n: bigint, d = 1n) {
    if (d === 0n) throw new Error("division by zero");
    if (d < 0n) {
      n = -n;
      d = -d;
    }
    const g = gcd(n, d) || 1n;
    this.n = n / g;
    this.d = d / g;
  }
  static of(x: number): Frac {
    return new Frac(BigInt(Math.round(x * 1000)), 1000n);
  }
  add(o: Frac): Frac {
    return new Frac(this.n * o.d + o.n * this.d, this.d * o.d);
  }
  sub(o: Frac): Frac {
    return new Frac(this.n * o.d - o.n * this.d, this.d * o.d);
  }
  mul(o: Frac): Frac {
    return new Frac(this.n * o.n, this.d * o.d);
  }
  div(o: Frac): Frac {
    return new Frac(this.n * o.d, this.d * o.n);
  }
  get sign(): number {
    return this.n < 0n ? -1 : this.n > 0n ? 1 : 0;
  }
  get value(): number {
    return Number(this.n) / Number(this.d);
  }
  toString(): string {
    return this.d === 1n ? `${this.n}` : `${this.n}/${this.d}`;
  }
}

export type Matrix = readonly (readonly number[])[];
export interface Equilibrium {
  readonly x: readonly Frac[];
  readonly y: readonly Frac[];
}

const ZERO = new Frac(0n), ONE = new Frac(1n);

function solve(a: Frac[][], b: Frac[]): Frac[] | null {
  const n = b.length, m = a.map((r, i) => [...r, b[i]!]);
  for (let k = 0; k < n; k++) {
    const p = m.findIndex((r, i) => i >= k && r[k]!.sign !== 0);
    if (p < 0) return null;
    [m[k], m[p]] = [m[p]!, m[k]!];
    const inv = m[k]![k]!;
    m[k] = m[k]!.map((v) => v.div(inv));
    for (let i = 0; i < n; i++) {
      const f = m[i]![k]!;
      if (i !== k && f.sign !== 0) m[i] = m[i]!.map((v, j) => v.sub(f.mul(m[k]![j]!)));
    }
  }
  return m.map((r) => r[n]!);
}

function subsets(n: number, k: number): number[][] {
  const out: number[][] = [];
  for (let mask = 0; mask < 1 << n; mask++) {
    const s = [...Array(n).keys()].filter((i) => (mask >> i) & 1);
    if (s.length === k) out.push(s);
  }
  return out;
}

/** Equal-support equilibria: all of them when the game is nondegenerate. */
export function equilibria(a: Matrix, b: Matrix): Equilibrium[] {
  const m = a.length, n = a[0]!.length;
  const A = a.map((r) => r.map(Frac.of)), B = b.map((r) => r.map(Frac.of));
  const out: Equilibrium[] = [];
  const mix = (pay: (i: number, j: number) => Frac, eq: number[], over: number[], size: number): Frac[] | null => {
    const k = over.length;
    const rows = eq.map((i) => [...over.map((j) => pay(i, j)), new Frac(-1n)]);
    rows.push([...over.map(() => ONE), ZERO]);
    const s = solve(rows, [...eq.map(() => ZERO), ONE]);
    if (!s || s.slice(0, k).some((v) => v.sign <= 0)) return null;
    const full = Array.from({ length: size }, () => ZERO);
    over.forEach((j, t) => (full[j] = s[t]!));
    return full;
  };
  const best = (p: Frac[], w: Frac[]): boolean => {
    let mx = p[0]!;
    for (const v of p) if (v.sub(mx).sign > 0) mx = v;
    return p.every((v, i) => w[i]!.sign === 0 || v.sub(mx).sign === 0);
  };
  for (let k = 1; k <= Math.min(m, n); k++)
    for (const r of subsets(m, k))
      for (const c of subsets(n, k)) {
        const y = mix((i, j) => A[i]![j]!, r, c, n), x = mix((j, i) => B[i]![j]!, c, r, m);
        if (!x || !y) continue;
        const ay = A.map((row) => row.reduce((s, v, j) => s.add(v.mul(y[j]!)), ZERO));
        const bx = [...Array(n).keys()].map((j) => B.reduce((s, row, i) => s.add(row[j]!.mul(x[i]!)), ZERO));
        if (best(ay, x) && best(bx, y)) out.push({ x, y });
      }
  return out;
}
