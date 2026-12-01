// Plate I: play Fleuret against its exact equilibrium, with a coach.
import { fleuret, type Plan } from "../data/games.ts";
import { button, h, hatch, keepFocus, line, path, picker, s, say, signed, stage, strong, text, type View } from "../dom.ts";
import { actionValues, bestResponse, Game } from "../engine/game.ts";

export function planProfile(g: Game, plan: Plan): Float64Array {
  const out = new Float64Array(g.size);
  g.infos.forEach((x, i) => x.actions.forEach((a, k) => (out[g.at(i) + k] = plan[g.players[x.player]!]?.[x.label]?.[a] ?? 0)));
  return out;
}

const ROMAN = ["", "I", "II", "III", "IV"];

/** A fencer drawn in hatched outline, lunging by `reach` in [0, 1]. */
function fencer(x: number, y: number, face: 1 | -1, reach: number, ink: string): SVGGElement {
  const g = s("g", { transform: `translate(${x} ${y}) scale(${face} 1)` });
  const k = 26 * reach;
  g.append(
    path(`M0 0 L${-16 - k} 62 L${-26 - k} 62 M0 0 L${22 + k} 60 L${34 + k} 60`, ink, 5),
    path(`M${-4} 4 C-8 -16 -6 -38 ${6 + k / 3} -52 L${18 + k / 3} -46 C12 -30 12 -12 10 4 Z`, ink, 2, "#faf4e6"),
    hatch(-6, -44, 20, 44, 3),
    s("circle", { cx: 13 + k / 3, cy: -64, r: 10, fill: "#faf4e6", stroke: ink, "stroke-width": 2 }),
    path(`M${6 + k / 3} -70 h14 M${7 + k / 3} -66 h14 M${6 + k / 3} -62 h14 M${7 + k / 3} -58 h13`, ink, 0.7),
    path(`M${14 + k / 3} -44 L${36 + k} -38`, ink, 5),
    path(`M${4 + k / 3} -44 L-18 -62 L-26 -54`, ink, 4),
    s("circle", { cx: 38 + k, cy: -38, r: 6, fill: "#e0c36a", stroke: ink, "stroke-width": 1.5 }),
    line(40 + k, -38, 108 + k, -46, ink, 2),
  );
  return g;
}

class Bout {
  readonly g = new Game(fleuret);
  readonly eq = planProfile(this.g, fleuret.equilibrium);
  readonly seen = new Float64Array(this.g.size);
  me = 0;
  node = 0;
  score = 0;
  rounds = 0;
  lost = 0;
  history: { score: number; par: number }[] = [{ score: 0, par: 0 }];
  log: string[] = [];
  private readonly fig: HTMLElement;
  private readonly options: HTMLElement;
  private readonly coach: HTMLElement;
  private readonly tally: HTMLElement;
  private readonly chart: HTMLElement;

  constructor(root: HTMLElement) {
    this.fig = h("figure", { class: "figure" });
    this.options = h("div", { class: "row" });
    this.coach = h("div", { class: "say", "aria-live": "polite" });
    this.tally = h("div");
    this.chart = h("figure", { class: "figure" });
    const rules = h("details", {}, h("summary", {}, "Rules of Fleuret"),
      h("p", {}, "Each fencer is dealt a different blade, of temper I to IV, and sees only their own. When blades cross the stronger temper wins, except that I slips past IV."),
      h("p", {}, "The Attack waits (stake 1), feints (stake 2) or lunges (stake 3). After a wait the Defence may wait, or press and double the stake. After a feint it may retire and concede 1, parry at 2, or counter for 4, which the Attack must hold or concede 2. After a lunge it may retire and concede 1, or parry at 3."));
    root.append(h("div", { class: "cols" },
      h("div", {}, this.fig, this.options, this.coach),
      h("div", {}, picker("You fence the", [["0", "Attack"], ["1", "Defence"]], (v) => this.restart(Number(v))), this.tally, this.chart, rules)));
    document.addEventListener("keydown", (e) => {
      if (root.hidden || e.metaKey || e.ctrlKey || e.altKey || (e.target instanceof HTMLElement && /INPUT|SELECT/.test(e.target.tagName))) return;
      const b = this.options.querySelectorAll("button")[Number(e.key) - 1];
      if (b instanceof HTMLButtonElement) b.click();
    });
    this.restart(0);
  }
  private restart(me: number): void {
    this.me = me;
    this.seen.fill(0);
    this.score = this.rounds = this.lost = 0;
    this.history = [{ score: 0, par: 0 }];
    say(this.coach, "Choose with the buttons, or the keys 1, 2 and 3. The coach speaks after each move.");
    this.deal();
  }
  private par(): number {
    return this.me === 0 ? fleuret.value : -fleuret.value;
  }
  private deal(): void {
    this.node = 0;
    this.log = [];
    this.advance();
  }
  private sample(w: readonly number[]): number {
    let u = Math.random();
    for (let k = 0; k < w.length; k++) if ((u -= w[k]!) < 0) return k;
    return w.reduce((b, x, k) => (x > w[b]! ? k : b), 0);
  }
  private odds(info: number): number[] {
    return this.g.info(info).actions.map((_, k) => this.eq[this.g.at(info) + k]!);
  }
  private advance(): void {
    for (;;) {
      const n = this.g.node(this.node);
      if (n.kind === "chance") this.node = n.kids[this.sample(n.prob)]!;
      else if (n.kind === "move" && n.player !== this.me) {
        const k = this.sample(this.odds(n.info));
        this.log.push(`${this.g.players[n.player]}: ${this.g.info(n.info).actions[k]}`);
        this.node = n.kids[k]!;
      } else break;
    }
    const n = this.g.node(this.node);
    if (n.kind === "end") {
      const pay = n.pay[this.me]!;
      this.score += pay;
      this.rounds++;
      this.history.push({ score: this.score, par: this.rounds * this.par() });
    }
    this.draw();
  }
  private choose(k: number): void {
    const n = this.g.node(this.node), x = this.g.info(n.info), o = this.g.at(n.info);
    this.seen[o + k]! += 1;
    const vals = actionValues(this.g, this.eq, n.info), best = Math.max(...vals), cost = best - vals[k]!;
    this.lost += cost;
    const odds = this.odds(n.info).map((p, a) => `${x.actions[a]} ${(100 * p).toFixed(0)}%`).join(", ");
    const good = cost < 1e-9;
    say(this.coach, strong(good ? "Well chosen. " : `That gives up ${cost.toFixed(2)}. `),
      `With blade ${ROMAN[Number(x.label[0])]} here the equilibrium plays ${odds}. `,
      good ? "Against it, this move loses nothing; a habit of it might." : `Its best move was worth ${signed(best)}; yours, ${signed(vals[k]!)}.`);
    this.log.push(`You: ${x.actions[k]}`);
    this.node = n.kids[k]!;
    this.advance();
  }
  /** How much a perfect opponent would win against the player's habits. */
  private exploitable(): number {
    const mix = Float64Array.from(this.eq);
    this.g.infos.forEach((x, i) => {
      if (x.player !== this.me) return;
      const o = this.g.at(i);
      let t = 0;
      x.actions.forEach((_, k) => (t += this.seen[o + k]!));
      if (t > 0) x.actions.forEach((_, k) => (mix[o + k] = this.seen[o + k]! / t));
    });
    return this.par() + bestResponse(this.g, mix, 1 - this.me).value;
  }
  private tempers(): [number, number] {
    // The deal is the pair of chance edges on the way to the current node.
    const first = this.g.node(0);
    for (let a = 0; a < first.kids.length; a++) {
      const second = this.g.node(first.kids[a]!);
      for (let d = 0; d < second.kids.length; d++) {
        const lo = second.kids[d]!, hi = d + 1 < second.kids.length ? second.kids[d + 1]! : a + 1 < first.kids.length ? first.kids[a + 1]! : this.g.nodes.length;
        if (this.node >= lo && this.node < hi) return [Number(first.edge[a]), Number(second.edge[d])];
      }
    }
    return [0, 0];
  }
  private draw(): void {
    const n = this.g.node(this.node), end = n.kind === "end", [a, d] = this.tempers();
    const svg = stage(460, 320, "Two fencers on the piste");
    svg.append(line(12, 226, 448, 226, "#2b2118", 2), hatch(12, 228, 436, 12, 5));
    const said = (p: number): string => this.log.filter((m) => m.startsWith(p === this.me ? "You" : this.g.players[p]!)).join(" ");
    const aReach = /lunge|hold/.test(said(0)) ? 1 : /feint|parry/.test(said(0)) ? 0.6 : 0.1;
    const dReach = /counter|press/.test(said(1)) ? 0.9 : /parry/.test(said(1)) ? 0.5 : 0.1;
    svg.append(fencer(104, 162, 1, aReach, "#8a2b1c"), fencer(356, 162, -1, dReach, "#23476b"));
    const badge = (x: number, who: string, temper: number, known: boolean, ink: string): void => {
      svg.append(s("rect", { x: x - 80, y: 8, width: 160, height: 56, fill: "#f3ead7", stroke: ink, "stroke-width": 1.5 }),
        text(x, 31, who, 18, "middle", ink), text(x, 54, known ? `blade ${ROMAN[temper]}` : "blade unseen", 18, "middle", ink));
    };
    badge(94, this.me === 0 ? "Attack (you)" : "Attack", a, this.me === 0 || end, "#8a2b1c");
    badge(366, this.me === 1 ? "Defence (you)" : "Defence", d, this.me === 1 || end, "#23476b");
    const moves = this.log.length ? this.log : ["The salute. It is your move."];
    moves.slice(-4).forEach((m, k, all) => svg.append(text(230, 278 + (k - (all.length - 1) / 2) * 21, m, 18)));
    if (end) svg.append(text(230, 96, `${signed(n.pay[this.me]!)} point${Math.abs(n.pay[this.me]!) === 1 ? "" : "s"}`, 26, "middle", n.pay[this.me]! >= 0 ? "#4a6328" : "#8a2b1c"));
    this.fig.replaceChildren(svg);
    const choices = end ? [button("1. Salute and begin again", () => this.deal())] : this.g.info(n.info).actions.map((x, k) => button(`${k + 1}. ${x}`, () => this.choose(k)));
    keepFocus(this.options, () => this.options.replaceChildren(...choices), () => this.options.querySelector("button"));
    const row = (k: string, v: string): HTMLTableRowElement => h("tr", {}, h("th", { scope: "row" }, k), h("td", { class: "n" }, v));
    this.tally.replaceChildren(h("h3", {}, "The reckoning"), h("table", {}, h("tbody", {},
      row("Bouts fought", `${this.rounds}`), row("Your score", signed(this.score)), row("Par at equilibrium", signed(this.rounds * this.par())),
      row("Given up by choices", this.lost.toFixed(2)), row("Your habits, if read, would cost each bout", this.exploitable().toFixed(3)))));
    this.plot();
  }
  private plot(): void {
    const w = 360, ht = 130, svg = stage(w, ht, "Score against par over time");
    const pts = this.history.slice(-60), lo = Math.min(-2, ...pts.map((p) => Math.min(p.score, p.par))), hi = Math.max(2, ...pts.map((p) => Math.max(p.score, p.par)));
    const X = (k: number): number => 34 + (k / Math.max(8, pts.length - 1)) * (w - 44), Y = (v: number): number => 10 + ((hi - v) / (hi - lo)) * (ht - 30);
    svg.append(line(34, Y(0), w - 10, Y(0), "#b9a47c"), text(28, Y(0) + 4, "0", 12, "end"));
    for (const [v, y] of [[hi, Y(hi) + 8], [lo, Y(lo)]] as const) if (Math.abs(y - Y(0) - 4) > 15) svg.append(text(28, y, v.toFixed(0).replace("-", "\u2212"), 12, "end"));
    const draw = (f: (p: { score: number; par: number }) => number, ink: string, wd: number): void => {
      svg.append(path(pts.map((p, k) => `${k ? "L" : "M"}${X(k).toFixed(1)} ${Y(f(p)).toFixed(1)}`).join(""), ink, wd));
    };
    draw((p) => p.par, "#6a5a46", 1);
    draw((p) => p.score, "#8a2b1c", 2);
    svg.append(text(w - 10, ht - 4, "red: your score; brown: par", 12, "end"));
    this.chart.replaceChildren(svg);
  }
}

export const bout: View = {
  id: "bout",
  numeral: "I",
  title: "The Bout",
  lead: "Fleuret is a game of hidden tempers. Your opponent plays an exact equilibrium; the coach prices each of your moves against it.",
  build(root) {

    new Bout(root);
  },
};
