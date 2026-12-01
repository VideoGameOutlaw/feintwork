// Plate IV: deferred acceptance, one proposal at a time.
import { button, h, line, picker, s, say, stage, strong, text, type View } from "../dom.ts";
import { blockingPairs, galeShapley, type Prefs, type Step } from "../engine/match.ts";

const PUPILS = ["Agnes", "Bram", "Clara", "Dirk", "Elsa", "Floris"];
const MASTERS = ["Ulrich", "Vera", "Wolf", "Xenia", "Yorick", "Zita"];

class Pairing {
  private n = 4;
  private a: Prefs = [];
  private b: Prefs = [];
  private pupilsPropose = true;
  private steps: Step[] = [];
  private at = 0;
  private timer = 0;
  private readonly fig = h("figure", { class: "figure" });
  private readonly box = h("div", { class: "say", "aria-live": "polite" });
  private readonly table = h("div");
  private readonly run: HTMLButtonElement;

  private readonly root: HTMLElement;

  constructor(root: HTMLElement) {
    this.root = root;
    this.run = button("Play", () => this.toggle(), { "aria-pressed": "false" });
    root.append(
      h("div", { class: "row" },
        picker("Pairs", [["3", "three"], ["4", "four"], ["5", "five"], ["6", "six"]], (v) => {
          this.n = Number(v);
          this.shuffle();
        }),
        picker("Who asks", [["p", "pupils"], ["m", "masters"]], (v) => {
          this.pupilsPropose = v === "p";
          this.restart();
        }),
        button("New preferences", () => this.shuffle())),
      h("div", { class: "row" }, button("Back", () => this.go(this.at - 1)), button("Next", () => this.go(this.at + 1)), this.run, button("To the end", () => this.go(this.steps.length))),
      h("div", { class: "cols" }, h("div", {}, this.fig, this.box), this.table));
    root.querySelector("select")!.value = "4";
    this.shuffle();
  }
  private shuffle(): void {
    const list = (): number[] => {
      const v = [...Array(this.n).keys()];
      for (let i = v.length - 1; i > 0; i--) {
        const j = Math.floor(Math.random() * (i + 1));
        [v[i], v[j]] = [v[j]!, v[i]!];
      }
      return v;
    };
    this.a = Array.from({ length: this.n }, list);
    this.b = Array.from({ length: this.n }, list);
    this.restart();
  }
  private restart(): void {
    if (this.timer) this.toggle();
    this.steps = (this.pupilsPropose ? galeShapley(this.a, this.b) : galeShapley(this.b, this.a)).steps;
    this.go(0);
  }
  private toggle(): void {
    if (this.timer) {
      clearInterval(this.timer);
      this.timer = 0;
    } else {
      if (this.at >= this.steps.length) this.go(0);
      this.timer = window.setInterval(() => {
        if (!this.root.hidden) this.go(this.at + 1);
      }, 900);
    }
    this.run.textContent = this.timer ? "Pause" : "Play";
    this.run.setAttribute("aria-pressed", String(this.timer !== 0));
  }
  private go(k: number): void {
    this.at = Math.max(0, Math.min(this.steps.length, k));
    if (this.at >= this.steps.length && this.timer) this.toggle();
    this.draw();
  }
  private draw(): void {
    const [prop, recv] = this.pupilsPropose ? [PUPILS, MASTERS] : [MASTERS, PUPILS];
    const match = Array(this.n).fill(-1) as number[];
    for (const st of this.steps.slice(0, this.at)) {
      if (!st.accepted) continue;
      if (st.displaced >= 0) match[st.displaced] = -1;
      match[st.from] = st.to;
    }
    const last = this.steps[this.at - 1], w = 480, ht = 50 + this.n * 62, svg = stage(w, ht, "Proposals between the two sides");
    const Y = (i: number): number => 62 + i * 62, L = 126, R = w - 126;
    svg.append(text(L - 60, 24, "asking", 18, "middle", "#6a5a46"), text(R + 60, 24, "answering", 18, "middle", "#6a5a46"));
    match.forEach((j, i) => {
      if (j >= 0) svg.append(line(L, Y(i), R, Y(j), "#4a6328", 4));
    });
    if (last) {
      const l = line(L, Y(last.from), R, Y(last.to), last.accepted ? "#8a2b1c" : "#6a5a46", last.accepted ? 3 : 2);
      l.setAttribute("stroke-dasharray", last.accepted ? "1 0" : "7 7");
      svg.append(l);
      if (last.displaced >= 0) {
        const o = line(L, Y(last.displaced), R, Y(last.to), "#6a5a46", 2);
        o.setAttribute("stroke-dasharray", "2 7");
        svg.append(o);
      }
    }
    const tag = (x: number, y: number, name: string, ink: string): void => {
      svg.append(s("rect", { x: x - 54, y: y - 20, width: 108, height: 40, fill: "#f3ead7", stroke: ink, "stroke-width": 1.6 }), text(x, y + 6, name, 18, "middle", ink));
    };
    for (let i = 0; i < this.n; i++) {
      tag(L - 54, Y(i), prop[i]!, last?.from === i ? "#8a2b1c" : "#2b2118");
      tag(R + 54, Y(i), recv[i]!, last?.to === i ? "#8a2b1c" : "#2b2118");
    }
    this.fig.replaceChildren(svg);
    const [pa, pb] = this.pupilsPropose ? [this.a, this.b] : [this.b, this.a];
    if (!last) say(this.box, `Nobody is paired. ${this.steps.length} proposals will settle it.`);
    else if (this.at === this.steps.length) {
      const bad = blockingPairs(pa, pb, match).length, other = (this.pupilsPropose ? galeShapley(this.b, this.a) : galeShapley(this.a, this.b)).match;
      const same = other.every((i, j) => match[i] === j);
      say(this.box, strong(bad === 0 ? "Stable. " : "Unstable. "), `No two would both rather change. ${same ? "This is the only stable pairing: both sides asking gives the same." : "If the other side asked, a different stable pairing would result, better for them."}`);
    } else
      say(this.box, strong(`${this.at} of ${this.steps.length}. `), `${prop[last.from]} asks ${recv[last.to]}, who ${last.accepted ? (last.displaced >= 0 ? `accepts and turns away ${prop[last.displaced]}.` : "accepts for now.") : "prefers the present partner and declines."}`);
    const prefs = (names: string[], lists: Prefs, others: string[], cur: (i: number) => number): HTMLTableElement =>
      h("table", {}, h("tbody", {}, ...lists.map((l, i) => h("tr", {}, h("th", { scope: "row" }, names[i]!), h("td", {}, ...l.flatMap((j, k) => [k ? ", " : "", cur(i) === j ? strong(others[j]!) : others[j]!]))))));
    this.table.replaceChildren(h("h3", {}, "Whom each prefers, best first"), prefs(prop, pa, recv, (i) => match[i]!), h("h3", {}, "And on the other side"), prefs(recv, pb, prop, (j) => match.indexOf(j)));
  }
}

export const pairing: View = {
  id: "pairing",
  numeral: "IV",
  title: "The Pairing",
  lead: "Pupils and masters rank one another. One side asks in order of preference; the other holds the best offer so far. The result cannot be undone by any two who would both rather.",
  build(root) {
    new Pairing(root);
  },
};
