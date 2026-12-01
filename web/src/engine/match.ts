// Deferred acceptance with a step log for the animation.
export type Prefs = readonly (readonly number[])[];
export interface Step {
  readonly from: number;
  readonly to: number;
  readonly accepted: boolean;
  readonly displaced: number;
}

export function galeShapley(a: Prefs, b: Prefs): { match: number[]; steps: Step[] } {
  const match = a.map(() => -1), held = b.map(() => -1), next = a.map(() => 0), steps: Step[] = [];
  const free = a.map((_, i) => i);
  while (free.length) {
    const i = free[0]!, j = a[i]![next[i]!];
    if (j === undefined) {
      free.shift();
      continue;
    }
    next[i]!++;
    const rank = b[j]!.indexOf(i), cur = held[j]!;
    const accepted = rank >= 0 && (cur < 0 || rank < b[j]!.indexOf(cur));
    steps.push({ from: i, to: j, accepted, displaced: accepted ? cur : -1 });
    if (!accepted) continue;
    free.shift();
    if (cur >= 0) {
      match[cur] = -1;
      free.unshift(cur);
    }
    match[i] = j;
    held[j] = i;
  }
  return { match, steps };
}

export function blockingPairs(a: Prefs, b: Prefs, match: readonly number[]): [number, number][] {
  const out: [number, number][] = [];
  a.forEach((list, i) =>
    list.forEach((j, r) => {
      const mine = match[i]! < 0 ? Infinity : list.indexOf(match[i]!);
      const holder = match.indexOf(j);
      const rank = b[j]!.indexOf(i);
      if (rank >= 0 && r < mine && (holder < 0 || rank < b[j]!.indexOf(holder))) out.push([i, j]);
    }),
  );
  return out;
}
