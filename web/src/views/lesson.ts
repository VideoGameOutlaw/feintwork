// Plate II: regret and strategies converging on a game tree.
import { fleuret, kuhn } from "../data/games.ts";
import { button, h, line, path, picker, s, stage, text, type View } from "../dom.ts";
import { Cfr, type Variant } from "../engine/cfr.ts";
import { Game, nashConv } from "../engine/game.ts";

class Lesson {
  private g = new Game(kuhn);
  private cfr = new Cfr(this.g, "cfr+");
  private variant: Variant = "cfr+";
  private deal = 0;
  private info = 0;
  private curve: [number, number][] = [];
  private timer = 0;
  private readonly tree = h("figure", { class: "figure" });
  private readonly chart = h("figure", { class: "figure" });
  private readonly bars = h("figure", { class: "figure" });
  private readonly dealBox = h("span");
  private readonly status = h("p", { class: "note", "aria-live": "off" });
  private readonly run: HTMLButtonElement;

  private readonly root: HTMLElement;

  constructor(root: HTMLElement) {
    this.root = root;
    this.run = button("Run", () => this.toggle(), { "aria-pressed": "false" });
    root.append(
      h("div", { class: "row" },
        picker("Game", [["kuhn", "Kuhn"], ["fleuret", "Fleuret"]], (v) => {
          this.g = new Game(v === "kuhn" ? kuhn : fleuret);
          this.deal = this.info = 0;
          this.reset();
        }),
        picker("Method", [["cfr+", "CFR+"], ["cfr", "CFR"], ["linear", "Linear CFR"]], (v) => {
          this.variant = v as Variant;
          this.reset();
        }),
        this.dealBox),
      h("div", { class: "row" }, button("Step", () => this.advance(1)), button("Ten steps", () => this.advance(10)), this.run, button("Reset", () => this.reset()), this.status),
      h("div", { class: "cols" },
        h("div", {}, this.tree, h("p", { class: "note" }, "One deal of the tree. Branch weight is the average strategy. Choose a decision, by pointer or by Tab and Enter, to see its regrets.")),
        h("div", {}, h("h3", {}, "Distance from equilibrium"), this.chart, h("h3", {}, "Regret at the chosen decision"), this.bars)));
    this.reset();
  }
  private deals(): { label: string; node: number }[] {
    const out: { label: string; node: number }[] = [];
    const walk = (n: number, label: string[]): void => {
      const x = this.g.node(n);
      if (x.kind === "chance") x.kids.forEach((c, k) => walk(c, [...label, x.edge[k]!]));
      else out.push({ label: label.join(" against "), node: n });
    };
    walk(0, []);
    return out;
  }
  private toggle(): void {
    if (this.timer) {
      clearInterval(this.timer);
      this.timer = 0;
    } else {
      this.timer = window.setInterval(() => {
        if (this.root.hidden) return;
        this.advance(this.cfr.t < 20 ? 1 : this.cfr.t < 200 ? 5 : 20);
        if (this.cfr.t >= 4000) this.toggle();
      }, 120);
    }
    this.run.textContent = this.timer ? "Pause" : "Run";
    this.run.setAttribute("aria-pressed", String(this.timer !== 0));
  }
  private reset(): void {
    if (this.timer) this.toggle();
    this.cfr = new Cfr(this.g, this.variant);
    this.curve = [];
    const d = this.deals();
    const p = picker("Deal", d.map((x, k) => [String(k), x.label]), (v) => {
      this.deal = Number(v);
      this.draw();
    });
    p.querySelector("select")!.value = String(this.deal);
    this.dealBox.replaceChildren(p);
    this.draw();
  }
  private advance(k: number): void {
    this.cfr.step(k);
    this.curve.push([this.cfr.t, Math.max(1e-12, nashConv(this.g, this.cfr.average()))]);
    if (this.curve.length > 400) this.curve = this.curve.filter((_, i) => i % 2 === 1);
    this.draw();
  }
  private draw(): void {
    const avg = this.cfr.average(), nc = nashConv(this.g, avg);
    this.status.textContent = `${this.cfr.t} iterations, NashConv ${nc < 1e-3 ? nc.toExponential(2) : nc.toFixed(4)}`;
    this.drawTree(avg);
    this.drawChart();
    this.drawBars();
  }
  private drawTree(avg: Float64Array): void {
    const top = this.deals()[this.deal]!.node, xs = new Map<number, number>(), ys = new Map<number, number>();
    let leaves = 0, depth = 0;
    const place = (n: number, d: number): number => {
      const x = this.g.node(n);
      depth = Math.max(depth, d);
      ys.set(n, d);
      const at = x.kids.length ? x.kids.map((c) => place(c, d + 1)).reduce((a, b) => a + b) / x.kids.length : leaves++;
      xs.set(n, at);
      return at;
    };
    place(top, 0);
    const w = Math.max(360, leaves * 56), ht = 70 + depth * 96, svg = stage(w, ht, "Game tree for one deal");
    svg.setAttribute("role", "group"); // holds focusable decisions
    const X = (n: number): number => 40 + (xs.get(n)! / Math.max(1, leaves - 1)) * (w - 80), Y = (n: number): number => 30 + ys.get(n)! * 96;
    const dots: SVGElement[] = [];
    const walk = (n: number): void => {
      const x = this.g.node(n);
      x.kids.forEach((c, k) => {
        const p = avg[this.g.at(x.info) + k]!;
        svg.append(line(X(n), Y(n), X(c), Y(c), x.player === 0 ? "#8a2b1c" : "#23476b", 0.6 + 7 * p));
        const t = k % 2 ? 0.72 : 0.5, label = text(X(n) + (X(c) - X(n)) * t, Y(n) + (Y(c) - Y(n)) * t, this.g.info(x.info).actions[k]!, 17);
        label.setAttribute("paint-order", "stroke");
        label.setAttribute("stroke", "#faf4e6");
        label.setAttribute("stroke-width", "5");
        dots.push(label);
        walk(c);
      });
      if (x.kind === "end") dots.push(text(X(n), Y(n) + 18, `${x.pay[0]! > 0 ? "+" : ""}${x.pay[0]}`.replace("-", "−"), 16));
      else {
        const pick = (): void => {
          this.info = x.info;
          this.draw();
          const again = this.tree.querySelector(`[data-info="${x.info}"]`);
          if (again instanceof SVGElement) again.focus();
        };
        const g = s("g", { class: "stem", tabindex: 0, role: "button", "data-info": x.info, "aria-label": `${this.g.players[x.player]} knowing ${this.g.info(x.info).label}` },
          s("circle", { class: "knot", cx: X(n), cy: Y(n), r: 13, fill: x.info === this.info ? "#e0c36a" : "#faf4e6", stroke: x.player === 0 ? "#8a2b1c" : "#23476b", "stroke-width": 2.5 }),
          text(X(n), Y(n) + 5, this.g.players[x.player]![0]!, 17));
        g.addEventListener("click", pick);
        g.addEventListener("keydown", (e) => {
          if (e.key === "Enter" || e.key === " ") {
            e.preventDefault();
            pick();
          }
        });
        dots.push(g);
      }
    };
    walk(top);
    svg.append(...dots);
    this.tree.replaceChildren(svg);
  }
  private drawChart(): void {
    const w = 360, ht = 190, svg = stage(w, ht, "NashConv against iterations, both on logarithmic scales");
    const t1 = Math.max(100, this.cfr.t), lo = Math.min(-2, Math.floor(Math.log10(Math.min(1, ...this.curve.map((p) => p[1])))));
    const X = (t: number): number => 46 + (Math.log10(Math.max(1, t)) / Math.log10(t1)) * (w - 60), Y = (v: number): number => 12 + ((1 - Math.log10(v)) / (1 - lo)) * (ht - 44);
    for (let e = lo; e <= 1; e += Math.ceil((1 - lo) / 5)) svg.append(line(46, Y(10 ** e), w - 12, Y(10 ** e), "#d9c8a0", 0.8), text(40, Y(10 ** e) + 4, e === 0 ? "1" : e === 1 ? "10" : `1e−${-e}`, 12, "end"));
    for (let t = 1; t <= t1; t *= 10) svg.append(text(X(t), ht - 14, `${t}`, 12));
    if (this.curve.length) svg.append(path(this.curve.map(([t, v], k) => `${k ? "L" : "M"}${X(t).toFixed(1)} ${Y(v).toFixed(1)}`).join(""), "#8a2b1c", 2));
    else svg.append(text(w / 2, ht / 2, "take a step to begin the line", 15));
    svg.append(text(w / 2, ht - 1, "iterations", 12));
    this.chart.replaceChildren(svg);
  }
  private drawBars(): void {
    const x = this.g.info(this.info), o = this.g.at(this.info), avg = this.cfr.average();
    const rows = x.actions.length, w = 360, svg = stage(w, 34 + rows * 44, `Regret of ${this.g.players[x.player]} knowing ${x.label}`);
    const regs = x.actions.map((_, k) => this.cfr.regret[o + k]!), mx = Math.max(1e-9, ...regs.map(Math.abs));
    svg.append(text(4, 16, `${this.g.players[x.player]} knowing “${x.label}”`, 14, "start"));
    x.actions.forEach((a, k) => {
      const y = 28 + k * 44, len = (Math.abs(regs[k]!) / mx) * 110;
      svg.append(text(4, y + 16, a, 15, "start"),
        s("rect", { x: 190 + (regs[k]! < 0 ? -len : 0), y: y + 3, width: Math.max(1, len), height: 14, fill: regs[k]! < 0 ? "#c9b994" : "#8a2b1c" }),
        line(190, y, 190, y + 34, "#2b2118", 0.8),
        s("rect", { x: 190, y: y + 20, width: Math.max(1, 110 * avg[o + k]!), height: 10, fill: "#e0c36a", stroke: "#2b2118", "stroke-width": 0.6 }),
        text(308, y + 16, regs[k]!.toFixed(2).replace("-", "−"), 13, "start"), text(308, y + 32, `${(100 * avg[o + k]!).toFixed(1)}%`, 13, "start"));
    });
    this.bars.replaceChildren(svg, h("figcaption", {}, "Red: cumulative regret. Gilt: average frequency."));
  }
}

export const lesson: View = {
  id: "lesson",
  numeral: "II",
  title: "The Lesson",
  lead: "Two students who remember only what they regret. Each round they lean toward what they wish they had played, and their averages drift to equilibrium.",
  build(root) {
    new Lesson(root);
  },
};
