// Counterfactual regret minimisation, mirroring the C++ solver step for step.
import { type Game, weight } from "./game.ts";

export type Variant = "cfr" | "cfr+" | "linear";

export class Cfr {
  readonly g: Game;
  readonly variant: Variant;
  readonly regret: Float64Array;
  readonly sum: Float64Array;
  readonly current: Float64Array;
  t = 0;

  constructor(g: Game, variant: Variant) {
    this.g = g;
    this.variant = variant;
    this.regret = new Float64Array(g.size);
    this.sum = new Float64Array(g.size);
    this.current = new Float64Array(g.size);
    for (let p = 0; p < g.players.length; p++) this.refresh(p);
  }
  step(count = 1): void {
    for (let k = 0; k < count; k++) {
      for (let p = 0; p < this.g.players.length; p++) this.update(p);
      this.t++;
    }
  }
  average(): Float64Array {
    const s = new Float64Array(this.g.size);
    this.g.infos.forEach((x, i) => {
      const o = this.g.at(i), n = x.actions.length;
      let t = 0;
      for (let a = 0; a < n; a++) t += this.sum[o + a]!;
      for (let a = 0; a < n; a++) s[o + a] = t > 0 ? this.sum[o + a]! / t : 1 / n;
    });
    return s;
  }
  private refresh(player: number): void {
    this.g.infos.forEach((x, i) => {
      if (x.player !== player) return;
      const o = this.g.at(i), n = x.actions.length;
      let t = 0;
      for (let a = 0; a < n; a++) t += this.current[o + a] = Math.max(0, this.regret[o + a]!);
      for (let a = 0; a < n; a++) this.current[o + a] = t > 0 ? this.current[o + a]! / t : 1 / n;
    });
  }
  private update(player: number): void {
    const g = this.g, len = g.nodes.length;
    const own = new Float64Array(len), others = new Float64Array(len), v = new Float64Array(len);
    own[0] = others[0] = 1;
    for (let i = 0; i < len; i++) {
      const n = g.node(i);
      n.kids.forEach((c, k) => {
        const w = weight(g, this.current, n, k), mine = n.kind === "move" && n.player === player;
        own[c] = mine ? own[i]! * w : own[i]!;
        others[c] = mine ? others[i]! : others[i]! * w;
      });
    }
    const inst = new Float64Array(g.size);
    for (let i = len - 1; i >= 0; i--) {
      const n = g.node(i);
      if (n.kind === "end") {
        v[i] = n.pay[player]!;
        continue;
      }
      n.kids.forEach((c, k) => (v[i]! += weight(g, this.current, n, k) * v[c]!));
      if (n.player === player) n.kids.forEach((c, k) => (inst[g.at(n.info) + k]! += others[i]! * (v[c]! - v[i]!)));
    }
    const t = this.t + 1, decay = t / (t + 1);
    g.infos.forEach((x, i) => {
      if (x.player !== player) return;
      const reach = own[g.members[i]![0]!]!;
      for (let k = g.at(i); k < g.at(i) + x.actions.length; k++) {
        this.sum[k]! += (this.variant === "cfr+" ? t : 1) * reach * this.current[k]!;
        this.regret[k]! += inst[k]!;
        if (this.variant === "cfr+") this.regret[k] = Math.max(0, this.regret[k]!);
        if (this.variant === "linear") {
          this.regret[k]! *= decay;
          this.sum[k]! *= decay;
        }
      }
    });
    this.refresh(player);
  }
}
