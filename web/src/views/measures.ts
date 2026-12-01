// Plate III: best responses and equilibria of 2x2 and 3x3 games being edited.
import { button, h, line, path, picker, s, stage, text, type View } from "../dom.ts";
import { equilibria, type Equilibrium } from "../engine/matrix.ts";

const PRESETS: Readonly<Record<string, { a: number[][]; b: number[][] }>> = {
  "Matching pennies": { a: [[1, -1], [-1, 1]], b: [[-1, 1], [1, -1]] },
  "Parry and lunge": { a: [[2, -1], [-1, 1]], b: [[-1, 1], [2, -1]] },
  "Two salutes": { a: [[3, 0], [0, 2]], b: [[2, 0], [0, 3]] },
  "Standoff": { a: [[0, 4], [1, 3]], b: [[0, 1], [4, 3]] },
  "Three lines": { a: [[0, -1, 2], [2, 0, -1], [-1, 2, 0]], b: [[0, 2, -1], [-1, 0, 2], [2, -1, 0]] },
  "Measure and tempo": { a: [[4, 1, 2], [2, 3, 1], [1, 2, 4]], b: [[1, 3, 2], [4, 1, 2], [2, 2, 3]] },
};
const INK = ["#8a2b1c", "#23476b", "#4a6328"];
const WASH = ["#e7c3b4", "#bfcddb", "#cdd6b4"];

class Measures {
  private a: number[][] = [];
  private b: number[][] = [];
  private readonly grid = h("div");
  private readonly fig = h("figure", { class: "figure" });
  private readonly list = h("div", { "aria-live": "polite" });

  constructor(root: HTMLElement) {
    const names = Object.keys(PRESETS);
    root.append(h("div", { class: "cols" },
      h("div", {}, this.fig),
      h("div", {},
        h("div", { class: "row" }, picker("Begin from", names.map((n) => [n, n]), (n) => this.load(n))),
        h("div", { class: "row" }, button("Two by two", () => this.resize(2)), button("Three by three", () => this.resize(3)), button("At random", () => this.random())),
        this.grid, h("p", { class: "note" }, "In each square the first number is paid to the row player, the second to the column player."), this.list)));
    this.load(names[0]!);
  }
  private load(name: string): void {
    const p = PRESETS[name]!;
    this.a = p.a.map((r) => [...r]);
    this.b = p.b.map((r) => [...r]);
    this.edit();
  }
  private resize(n: number): void {
    const pad = (m: number[][]): number[][] => Array.from({ length: n }, (_, i) => Array.from({ length: n }, (_, j) => m[i]?.[j] ?? 0));
    this.a = pad(this.a);
    this.b = pad(this.b);
    this.edit();
  }
  private random(): void {
    const n = this.a.length, roll = (): number[][] => Array.from({ length: n }, () => Array.from({ length: n }, () => Math.floor(Math.random() * 19) - 9));
    this.a = roll();
    this.b = roll();
    this.edit();
  }
  private edit(): void {
    const n = this.a.length, box = h("div", { class: "matrix", style: `grid-template-columns: repeat(${n}, minmax(0, 1fr))` });
    for (let i = 0; i < n; i++)
      for (let j = 0; j < n; j++) {
        const field = (m: number[][], who: string): HTMLInputElement => {
          const f = h("input", { type: "number", step: "any", value: m[i]![j]!, "aria-label": `${who} payoff at row ${i + 1}, column ${j + 1}` });
          f.addEventListener("input", () => {
            const v = Number(f.value);
            if (f.value === "" || !Number.isFinite(v) || Math.abs(v) > 1e6) return;
            m[i]![j] = v;
            this.draw();
          });
          return f;
        };
        box.append(h("div", { class: "cell" }, field(this.a, "Row"), field(this.b, "Column")));
      }
    this.grid.replaceChildren(box);
    this.draw();
  }
  private draw(): void {
    const eqs = equilibria(this.a, this.b);
    this.fig.replaceChildren(this.a.length === 2 ? this.square(eqs) : this.triangles(eqs));
    const cells = (v: readonly { toString(): string }[]): string => v.map(String).join(", ");
    this.list.replaceChildren(h("h3", {}, eqs.length === 1 ? "One equilibrium" : `${eqs.length} equilibria`),
      eqs.length ? h("table", {}, h("thead", {}, h("tr", {}, h("th", {}, "Row plays"), h("th", {}, "Column plays"))),
        h("tbody", {}, ...eqs.map((e) => h("tr", {}, h("td", {}, cells(e.x)), h("td", {}, cells(e.y))))))
      : h("p", {}, "None on equal supports: this game is degenerate."),
      h("p", { class: "note" }, "Payoffs are read to three decimals; fractions are exact. Equal supports find every equilibrium unless payoffs tie; tied games may have whole families."));
  }
  private square(eqs: readonly Equilibrium[]): SVGSVGElement {
    const w = 480, svg = stage(w, 500, "Best response curves in the unit square"), o = 60, z = 380;
    const X = (p: number): number => o + p * z, Y = (q: number): number => 30 + (1 - q) * z;
    svg.append(s("rect", { x: o, y: 30, width: z, height: z, fill: "#f3ead7", stroke: "#2b2118", "stroke-width": 1.5 }));
    for (let k = 1; k < 10; k++) svg.append(line(X(k / 10), Y(0), X(k / 10), Y(1), "#dfd0aa", 0.7), line(X(0), Y(k / 10), X(1), Y(k / 10), "#dfd0aa", 0.7));
    const { a, b } = this;
    // Gain of the first option over the second, as a line in the other's weight.
    const curve = (at0: number, at1: number): [number, number][] => {
      const own = (d: number): number => (d > 0 ? 1 : 0), slope = at1 - at0, t = slope ? -at0 / slope : -1;
      if (at0 === 0 && at1 === 0) return [[0, 0], [1, 0], [1, 1], [0, 1], [0, 0]];
      if (t <= 0 || t >= 1) {
        const side = own(at0 + at1);
        const pts: [number, number][] = [[side, 0], [side, 1]];
        if (t === 0) pts.unshift([1 - side, 0]);
        if (t === 1) pts.push([1 - side, 1]);
        return pts;
      }
      return [[own(at0), 0], [own(at0), t], [own(at1), t], [own(at1), 1]];
    };
    const row = curve(a[0]![1]! - a[1]![1]!, a[0]![0]! - a[1]![0]!), col = curve(b[1]![0]! - b[1]![1]!, b[0]![0]! - b[0]![1]!);
    const d = (pts: [number, number][]): string => pts.map(([x, y], k) => `${k ? "L" : "M"}${X(x)} ${Y(y)}`).join("");
    svg.append(path(d(row), INK[0]!, 5), path(d(col.map(([own, other]) => [other, own])), INK[1]!, 3));
    for (const e of eqs) svg.append(s("circle", { cx: X(e.x[0]!.value), cy: Y(e.y[0]!.value), r: 9, fill: "#e0c36a", stroke: "#2b2118", "stroke-width": 2 }));
    svg.append(text(X(0), 434, "0", 18), text(X(1), 434, "1", 18), text(50, Y(0) + 5, "0", 18, "end"), text(50, Y(1) + 5, "1", 18, "end"));
    svg.append(text(X(0.5), 440, "weight on the first row", 18), text(0, 0, "weight on the first column", 18));
    svg.lastElementChild!.setAttribute("transform", `translate(30 ${Y(0.5)}) rotate(-90)`);
    svg.append(text(X(0), 480, "red: row's reply", 18, "start", INK[0]!), text(X(1), 480, "blue: column's reply", 18, "end", INK[1]!));
    return svg;
  }
  private triangles(eqs: readonly Equilibrium[]): SVGSVGElement {
    const svg = stage(480, 570, "Best response regions over both players' mixtures");
    const panel = (cx: number, top: number, side: number, pay: (mine: number, other: number) => number, who: string, mix: string, marks: readonly (readonly number[])[]): void => {
      const ht = (side * Math.sqrt(3)) / 2, corners = [[cx, top], [cx - side / 2, top + ht], [cx + side / 2, top + ht]] as const;
      const at = (w: readonly number[]): [number, number] => [0, 1].map((k) => w.reduce((t, x, i) => t + x * corners[i]![k as 0 | 1], 0)) as [number, number];
      const placed: [number, number][] = corners.map(([x, y], k) => [x, k ? y + 18 : y - 6]);
      // Each best-reply region is the simplex cut by two half-planes.
      for (let r = 0; r < 3; r++) {
        let poly: number[][] = [[1, 0, 0], [0, 1, 0], [0, 0, 1]];
        for (let q = 0; q < 3; q++) {
          if (q === r) continue;
          const f = (w: number[]): number => w.reduce((t, x, k) => t + x * (pay(r, k) - pay(q, k)), 0);
          const next: number[][] = [];
          poly.forEach((p, i) => {
            const n = poly[(i + 1) % poly.length]!, fp = f(p), fn = f(n);
            if (fp >= 0) next.push(p);
            if (fp * fn < 0) next.push(p.map((x, k) => x + (n[k]! - x) * (fp / (fp - fn))));
          });
          poly = next;
        }
        if (poly.length < 3) continue;
        svg.append(s("path", { d: poly.map((p, i) => `${i ? "L" : "M"}${at(p).map((v) => v.toFixed(1)).join(" ")}`).join("") + "Z", fill: WASH[r]!, stroke: "#2b2118", "stroke-width": 1 }));
        const c = [0, 1, 2].map((k) => poly.reduce((t, p) => t + p[k]!, 0) / poly.length), [x, y] = at(c);
        // Slivers stay unlabelled rather than crowd a neighbour; colour tells.
        if (placed.some(([px, py]) => Math.abs(px - x) < 64 && Math.abs(py - y - 6) < 20)) continue;
        placed.push([x, y + 6]);
        svg.append(text(x, y + 6, `${who} ${r + 1}`, 18, "middle", INK[r]!));
      }
      svg.append(s("path", { d: corners.map((p, i) => `${i ? "L" : "M"}${p[0]} ${p[1]}`).join("") + "Z", fill: "none", stroke: "#2b2118", "stroke-width": 2 }));
      corners.forEach(([x, y], k) => svg.append(text(x, k ? y + 18 : y - 6, `${mix} ${k + 1}`, 17)));
      for (const m of marks) {
        const [x, y] = at(m);
        svg.append(s("circle", { cx: x, cy: y, r: 7, fill: "#e0c36a", stroke: "#2b2118", "stroke-width": 2 }));
      }
    };
    panel(240, 26, 250, (i, j) => this.a[i]![j]!, "row", "col", eqs.map((e) => e.y.map((v) => v.value)));
    panel(240, 306, 250, (j, i) => this.b[i]![j]!, "col", "row", eqs.map((e) => e.x.map((v) => v.value)));
    return svg;
  }
}

export const measures: View = {
  id: "measures",
  numeral: "III",
  title: "The Measures",
  lead: "Edit any payoff and the best replies are redrawn. Where the replies cross stands an equilibrium, marked in gilt and given in exact fractions.",
  build(root) {
    new Measures(root);
  },
};
