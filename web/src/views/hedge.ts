// Plate V: Quickset, a cutting game with its values written underneath.
import { button, h, keepFocus, line, path, picker, s, say, stage, strong, text, type View } from "../dom.ts";
import { type Cut, cuts, Hedge, type Wall, wallAt } from "../engine/cgt.ts";

const INK: Readonly<Record<string, string>> = { L: "#8a2b1c", R: "#23476b", N: "#4a6328" };
const KIND: Readonly<Record<string, string>> = { L: "red", R: "blue", N: "green" };

class Quickset {
  private readonly h = new Hedge();
  private parts: string[] = [];
  private red = true; // the reader cuts red stems
  private turn = true; // red to cut
  private over = false;
  private show = true;
  private tie: { strand: number; at: number; options: Cut[] } | null = null;
  private readonly fig = h("figure", { class: "figure" });
  private readonly box = h("div", { class: "say", "aria-live": "polite" });
  private readonly choice = h("div", { class: "row" });
  private readonly info = h("div");
  private readonly vals: HTMLButtonElement;

  constructor(root: HTMLElement) {
    this.vals = button("Values shown", () => {
      this.show = !this.show;
      this.vals.setAttribute("aria-pressed", String(this.show));
      this.draw();
    }, { "aria-pressed": "true" });
    root.append(
      h("div", { class: "row" }, picker("You cut", [["L", "red"], ["R", "blue"]], (v) => {
        this.red = v === "L";
        this.fresh();
      }), button("New hedge", () => this.fresh()), this.vals),
      h("div", { class: "cols" }, h("div", {}, this.fig, this.choice, this.box), this.info));
    this.fresh();
  }
  private fresh(): void {
    const stem = (): string => "LRN"[Math.floor(Math.random() * 2.35)]!;
    do this.parts = Array.from({ length: 3 }, () => Array.from({ length: 4 + Math.floor(Math.random() * 3) }, stem).join(""));
    while (!this.lively());
    this.turn = this.red;
    this.over = false;
    this.tie = null;
    say(this.box, "Cut a stem of your own colour, or a green one. The shorter side of its strand withers. Whoever cannot cut has lost. You cut first, and can win.");
    this.draw();
  }
  /** Hot enough to be worth fighting over, and won by whoever cuts first. */
  private lively(): boolean {
    const g = this.h.sum(this.parts);
    return this.h.pool.outcome(g) === "fuzzy" && this.h.pool.thermograph(g).temperature >= 0.5;
  }
  private cut(strand: number, c: Cut, who: string): void {
    const before = this.h.pool.name(this.h.sum(this.parts));
    this.parts = this.parts.map((p, k) => (k === strand ? c.to : p)).filter((p) => p.length > 0);
    this.turn = !this.turn;
    this.tie = null;
    say(this.box, strong(`${who} cut strand ${strand + 1}. `), this.show ? `The hedge went from ${before} to ${this.h.pool.name(this.h.sum(this.parts))}.` : "");
    this.finish(who);
  }
  private finish(who: string): void {
    if (!this.parts.some((p) => cuts(p, this.turn).length > 0)) {
      this.over = true;
      say(this.box, strong(who === "You" ? "The hedge is yours. " : "The hedge is lost. "), `${who === "You" ? "Your opponent" : "You"} cannot cut.`);
    }
    this.draw();
    if (!this.over && this.turn !== this.red) {
      const r = this.h.reply(this.parts, this.turn)!;
      window.setTimeout(() => {
        if (!this.over && this.turn !== this.red) this.cut(r.strand, r.cut, "Your opponent");
      }, 700);
    }
  }
  private press(strand: number, at: number): void {
    if (this.over || this.turn !== this.red) return;
    const options = cuts(this.parts[strand]!, this.red).filter((c) => c.at === at);
    if (options.length === 0) {
      say(this.box, strong("Not yours to cut. "), `You may cut ${this.red ? "red" : "blue"} and green stems.`);
      return;
    }
    if (options.length === 1) this.cut(strand, options[0]!, "You");
    else {
      this.tie = { strand, at, options };
      this.draw();
    }
  }
  private draw(): void {
    const w = 420, rows = Math.max(1, this.parts.length), svg = stage(w, 30 + rows * 112, "The hedge: strands of stems");
    svg.setAttribute("role", "group"); // holds focusable stems
    if (!this.parts.length) svg.append(text(w / 2, 70, "Nothing remains.", 20));
    this.parts.forEach((p, k) => {
      const y = 64 + k * 112, X = (i: number): number => 46 + i * 62;
      const stems: SVGElement[] = [];
      [...p].forEach((c, i) => {
        if (i + 1 < p.length) svg.append(path(`M${X(i)} ${y} Q${X(i) + 31} ${y + (i % 2 ? 14 : -14)} ${X(i + 1)} ${y}`, "#2b2118", 3));
        const g = s("g", { class: "stem", tabindex: 0, role: "button", "aria-label": `Strand ${k + 1}, stem ${i + 1} of ${p.length}, ${KIND[c]}` });
        for (const sg of [-1, 1]) g.append(path(`M${X(i)} ${y - 10} q${sg * 3} -20 ${sg * 22} -30 q${-sg * 1} 18 ${-sg * 22} 30`, INK[c]!, 1.4, "#faf4e6"));
        g.append(s("circle", { class: "knot", cx: X(i), cy: y, r: 15, fill: INK[c]!, stroke: "#2b2118", "stroke-width": this.tie?.strand === k && this.tie.at === i ? 5 : 1.5 }),
          text(X(i), y + 5, c === "L" ? "R" : c === "R" ? "B" : "G", 16, "middle", "#faf4e6"));
        // A generous invisible target for fingers.
        g.append(s("rect", { x: X(i) - 30, y: y - 42, width: 60, height: 66, fill: "transparent" }));
        g.addEventListener("click", () => this.press(k, i));
        g.addEventListener("keydown", (e) => {
          if (e.key === "Enter" || e.key === " ") {
            e.preventDefault();
            this.press(k, i);
          }
        });
        stems.push(g);
      });
      svg.append(...stems);
      svg.append(line(20, y + 42, w - 20, y + 42, "#d9c8a0"));
      if (this.show) {
        const g = this.h.value(p), t = this.h.pool.thermograph(g), label = this.h.pool.name(g);
        svg.append(text(30, y + 36, label.length > 30 ? `mean ${t.mean}, heat ${t.temperature}` : `value ${label}`, 17, "start", "#6a5a46"));
      }
    });
    keepFocus(this.fig, () => this.fig.replaceChildren(svg), () => this.fig.querySelector(".stem"));
    this.choice.replaceChildren(...(this.tie ? this.tie.options.map((c) => button(`Keep the stems ${c.keep} the cut`, () => this.cut(this.tie!.strand, c, "You"))) : []));
    this.side();
  }
  private side(): void {
    if (!this.show) {
      this.info.replaceChildren(h("p", { class: "note" }, "Values are hidden. Trust your eye."));
      return;
    }
    const g = this.h.sum(this.parts), t = this.h.pool.thermograph(g), name = this.h.pool.name(g);
    const words = { zero: "whoever cuts next loses", left: "red wins, whoever cuts", right: "blue wins, whoever cuts", fuzzy: "whoever cuts next wins" }[this.h.pool.outcome(g)];
    const row = (k: string, v: string): HTMLTableRowElement => h("tr", {}, h("th", { scope: "row" }, k), h("td", {}, v));
    this.info.replaceChildren(h("h3", {}, "The whole hedge"), h("table", {}, h("tbody", {},
      row("Value", name.length > 40 ? "a game too long to print" : name.replace(/([,|])/g, "$1​")), row("Means", words), row("Average worth", `${t.mean}`), row("Heat of the next cut", `${t.temperature}`))),
    h("h3", {}, "Its thermograph"), this.thermo(t.left, t.right, t.mean, t.temperature),
    h("p", { class: "note" }, "Positive numbers favour red. The mast stands at the average worth; its foot is as high as a cut is urgent."));
  }
  private thermo(left: Wall, right: Wall, mean: number, temp: number): HTMLElement {
    const w = 360, ht = 240, svg = stage(w, ht, `Thermograph with mean ${mean} and temperature ${temp}`);
    const all = [...left.pts, ...right.pts].map((p) => p[1]), lo = Math.min(mean, ...all) - 1, hi = Math.max(mean, ...all) + 1, top = Math.max(1, temp * 1.35 + 0.3);
    const X = (v: number): number => 24 + ((hi - v) / (hi - lo)) * (w - 48), Y = (k: number): number => ht - 34 - (k / top) * (ht - 56);
    svg.append(line(24, Y(0), w - 24, Y(0), "#2b2118", 1.2));
    const step = Math.ceil((hi - lo) / 7);
    for (let v = Math.ceil(lo); v <= hi; v += step) svg.append(line(X(v), Y(0), X(v), Y(0) + 5), text(X(v), Y(0) + 20, `${v}`.replace("-", "−"), 14));
    const draw = (wall: Wall, ink: string, wd: number): void => {
      const pts = [...wall.pts.map(([k, v]) => [X(v), Y(k)] as const), [X(wallAt(wall, top)), Y(top)] as const];
      svg.append(path(pts.map(([x, y], i) => `${i ? "L" : "M"}${x.toFixed(1)} ${y.toFixed(1)}`).join(""), ink, wd));
    };
    draw(left, "#8a2b1c", 4);
    draw(right, "#23476b", 2.5);
    return h("figure", { class: "figure" }, svg);
  }
}

export const hedge: View = {
  id: "hedge",
  numeral: "V",
  title: "Cut the Hedge",
  lead: "Quickset: three strands of stems, and a cut that withers the shorter side. Each strand has an exact value, and the values add.",
  build(root) {
    new Quickset(root);
  },
};
