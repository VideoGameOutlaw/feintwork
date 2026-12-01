// Extensive-form games in the JSON form printed by `feintwork tree`.

export interface Infoset {
  readonly player: number;
  readonly label: string;
  readonly actions: readonly string[];
}
export interface RawNode {
  readonly u?: readonly number[];
  readonly p?: readonly number[];
  readonly e?: readonly string[];
  readonly i?: number;
  readonly n?: readonly number[];
}
export interface RawGame {
  readonly name: string;
  readonly players: readonly string[];
  readonly infos: readonly Infoset[];
  readonly nodes: readonly RawNode[];
}

export interface Node {
  readonly kind: "end" | "chance" | "move";
  readonly pay: readonly number[];
  readonly prob: readonly number[];
  readonly edge: readonly string[];
  readonly info: number;
  readonly player: number;
  readonly kids: readonly number[];
}

export class Game {
  readonly name: string;
  readonly players: readonly string[];
  readonly infos: readonly Infoset[];
  readonly nodes: readonly Node[];
  readonly offset: readonly number[];
  readonly size: number;
  readonly members: readonly (readonly number[])[];

  constructor(raw: RawGame) {
    this.name = raw.name;
    this.players = raw.players;
    this.infos = raw.infos;
    this.nodes = raw.nodes.map((r): Node => {
      const info = r.i ?? -1;
      return {
        kind: r.u ? "end" : r.p ? "chance" : "move",
        pay: r.u ?? [],
        prob: r.p ?? [],
        edge: r.e ?? [],
        info,
        player: info >= 0 ? this.info(info).player : -1,
        kids: r.n ?? [],
      };
    });
    const offset: number[] = [];
    let size = 0;
    const members: number[][] = [];
    for (const s of raw.infos) {
      offset.push(size);
      size += s.actions.length;
      members.push([]);
    }
    this.nodes.forEach((n, k) => {
      if (n.kind === "move") members[n.info]!.push(k);
    });
    this.offset = offset;
    this.size = size;
    this.members = members;
  }
  info(i: number): Infoset {
    const s = this.infos[i];
    if (!s) throw new Error(`no information set ${i}`);
    return s;
  }
  node(n: number): Node {
    const x = this.nodes[n];
    if (!x) throw new Error(`no node ${n}`);
    return x;
  }
  at(i: number): number {
    return this.offset[i]!;
  }
}

export function uniform(g: Game): Float64Array {
  const s = new Float64Array(g.size);
  g.infos.forEach((x, i) => s.fill(1 / x.actions.length, g.at(i), g.at(i) + x.actions.length));
  return s;
}

/** Probability of child k of node n under profile s. */
export function weight(g: Game, s: Float64Array, n: Node, k: number): number {
  return n.kind === "chance" ? n.prob[k]! : s[g.at(n.info) + k]!;
}

/** Expected payoff of every node for one player, nodes being in pre-order. */
export function nodeValues(g: Game, s: Float64Array, player: number): Float64Array {
  const v = new Float64Array(g.nodes.length);
  for (let i = g.nodes.length - 1; i >= 0; i--) {
    const n = g.node(i);
    if (n.kind === "end") v[i] = n.pay[player]!;
    else n.kids.forEach((c, k) => (v[i]! += weight(g, s, n, k) * v[c]!));
  }
  return v;
}

/** Reach of every node by everyone except `player` (chance included). */
export function counterReach(g: Game, s: Float64Array, player: number): Float64Array {
  const r = new Float64Array(g.nodes.length);
  r[0] = 1;
  g.nodes.forEach((n, i) => {
    n.kids.forEach((c, k) => (r[c] = r[i]! * (n.kind === "move" && n.player === player ? 1 : weight(g, s, n, k))));
  });
  return r;
}

export interface Reply {
  readonly value: number;
  readonly choice: Int32Array;
}

export function bestResponse(g: Game, s: Float64Array, player: number): Reply {
  const reach = counterReach(g, s, player);
  const choice = new Int32Array(g.infos.length).fill(-1);
  const memo = new Float64Array(g.nodes.length).fill(NaN);
  const value = (i: number): number => {
    const known = memo[i]!;
    if (!Number.isNaN(known)) return known;
    const n = g.node(i);
    let v = 0;
    if (n.kind === "end") v = reach[i]! * n.pay[player]!;
    else if (n.player !== player) for (const c of n.kids) v += value(c);
    else {
      if (choice[n.info]! < 0) {
        let best = -Infinity;
        for (let k = 0; k < n.kids.length; k++) {
          let t = 0;
          for (const m of g.members[n.info]!) t += value(g.node(m).kids[k]!);
          if (t > best) {
            best = t;
            choice[n.info] = k;
          }
        }
      }
      v = value(n.kids[choice[n.info]!]!);
    }
    memo[i] = v;
    return v;
  };
  return { value: value(0), choice };
}

export function nashConv(g: Game, s: Float64Array): number {
  let t = 0;
  for (let p = 0; p < g.players.length; p++) t += bestResponse(g, s, p).value - nodeValues(g, s, p)[0]!;
  return t;
}

/** Value of each action at an information set against profile s, per visit. */
export function actionValues(g: Game, s: Float64Array, info: number): number[] {
  const player = g.info(info).player;
  const reach = counterReach(g, s, player);
  const v = nodeValues(g, s, player);
  let total = 0;
  const out = g.info(info).actions.map(() => 0);
  for (const m of g.members[info]!) {
    total += reach[m]!;
    g.node(m).kids.forEach((c, k) => (out[k]! += reach[m]! * v[c]!));
  }
  return out.map((x) => (total > 0 ? x / total : 0));
}
