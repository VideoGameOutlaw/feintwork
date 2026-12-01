// Runs the built page against a minimal DOM: every view must draw, respond to
// its controls, and keep its drawn text inside the drawing.
import assert from "node:assert/strict";
import test from "node:test";

class El {
  tagName: string;
  kids: (El | string)[] = [];
  attrs = new Map<string, string>();
  on = new Map<string, ((e: unknown) => void)[]>();
  value = "";
  hidden = false;
  tabIndex = 0;
  constructor(t: string) {
    this.tagName = t.toUpperCase();
  }
  setAttribute(k: string, v: string): void {
    this.attrs.set(k, v);
    if (k === "value") this.value = v;
  }
  getAttribute(k: string): string | null {
    return this.attrs.get(k) ?? null;
  }
  append(...c: (El | string)[]): void {
    this.kids.push(...c);
  }
  replaceChildren(...c: (El | string)[]): void {
    this.kids = c;
  }
  addEventListener(t: string, f: (e: unknown) => void): void {
    this.on.set(t, [...(this.on.get(t) ?? []), f]);
  }
  fire(t: string, e: object = {}): void {
    for (const f of this.on.get(t) ?? []) f({ preventDefault() {}, ...e });
  }
  click(): void {
    this.fire("click");
  }
  focus(): void {}
  contains(): boolean {
    return true;
  }
  get lastElementChild(): El | null {
    return this.kids.filter((k): k is El => k instanceof El).at(-1) ?? null;
  }
  get textContent(): string {
    return this.kids.map((k) => (k instanceof El ? k.textContent : k)).join("");
  }
  set textContent(t: string) {
    this.kids = [t];
  }
  all(pred: (e: El) => boolean): El[] {
    return this.kids.flatMap((k) => (k instanceof El ? [...(pred(k) ? [k] : []), ...k.all(pred)] : []));
  }
  querySelector(q: string): El | null {
    return this.querySelectorAll(q)[0] ?? null;
  }
  querySelectorAll(q: string): El[] {
    const m = /^\[data-info="(\d+)"\]$/.exec(q);
    return this.all((e) => (q.startsWith(".") ? e.getAttribute("class") === q.slice(1) : m ? e.getAttribute("data-info") === m[1] : e.tagName === q.toUpperCase()));
  }
}

const ids = new Map(["circle", "tabs", "plates"].map((i) => [i, new El("div")]));
const timers: (() => void)[] = [];
const keys: ((e: unknown) => void)[] = [];
const doc = {
  activeElement: null,
  createElement: (t: string) => new El(t),
  createElementNS: (_: string, t: string) => new El(t),
  getElementById: (i: string) => ids.get(i),
  addEventListener: (_: string, f: (e: unknown) => void) => keys.push(f),
};
const win = { setInterval: (f: () => void) => timers.push(f), setTimeout: (f: () => void) => timers.push(f) };
Object.assign(globalThis, { document: doc, window: win, location: { hash: "" }, history: { replaceState() {} }, HTMLElement: El, SVGElement: El, HTMLButtonElement: El, clearInterval: () => (timers.length = 0) });

function inside(root: El, where: string): void {
  for (const svg of root.all((e) => e.tagName === "SVG")) {
    const box = svg.getAttribute("viewBox")!.split(" ").map(Number);
    assert.ok(svg.kids.length > 0, `${where}: empty drawing`);
    const boxes: [number, number, number, number, string][] = [];
    for (const t of svg.all((e) => e.tagName === "TEXT")) {
      if (t.getAttribute("transform")) continue;
      const x = Number(t.getAttribute("x")), y = Number(t.getAttribute("y")), size = Number(t.getAttribute("font-size"));
      const w = t.textContent.length * size * 0.52, a = t.getAttribute("text-anchor");
      const left = a === "start" ? x : a === "end" ? x - w : x - w / 2;
      assert.ok(left >= -3 && left + w <= box[2]! + 3 && y <= box[3]! + 2 && y - size >= -6, `${where}: "${t.textContent}" at ${left.toFixed(0)}..${(left + w).toFixed(0)},${y} leaves ${box[2]}x${box[3]}`);
      assert.ok(!/NaN|undefined|Infinity/.test(t.textContent), `${where}: ${t.textContent}`);
      for (const [l, u, r, d, other] of boxes)
        assert.ok(left >= r - 2 || left + w <= l + 2 || y - size * 0.75 >= d - 1 || y <= u + 1, `${where}: "${t.textContent}" covers "${other}"`);
      boxes.push([left, y - size * 0.75, left + w, y, t.textContent]);
      // Legible when the drawing is scaled to a 375px phone (about 320px wide).
      assert.ok(size * Math.min(1, 320 / box[2]!) >= 10, `${where}: "${t.textContent}" would be ${(size * 320) / box[2]!}px on a phone`);
    }
    for (const e of svg.all(() => true)) for (const [k, v] of e.attrs) assert.ok(!/NaN|undefined|Infinity/.test(v), `${where}: ${k}=${v}`);
  }
  assert.ok(!/NaN|undefined/.test(root.textContent), `${where}: ${root.textContent}`);
}

await import(new URL("../dist/js/main.js", import.meta.url).href);
const tabs = ids.get("tabs")!.kids as El[], panels = ids.get("plates")!.kids as El[];
const open = (k: number): El => {
  tabs[k]!.click();
  assert.equal(panels[k]!.hidden, false);
  return panels[k]!;
};
const press = (p: El, label: string): void => {
  const b = p.all((e) => e.tagName === "BUTTON" && e.textContent.startsWith(label))[0];
  assert.ok(b, `no button ${label}`);
  b.click();
};
const change = (p: El, k: number, v: string): void => {
  const s = p.querySelectorAll("select")[k]!;
  s.value = v;
  s.fire("change");
};

test("tabs move with the arrow keys", () => {
  tabs[0]!.fire("keydown", { key: "ArrowLeft" });
  assert.equal(tabs[4]!.getAttribute("aria-selected"), "true");
  tabs[4]!.fire("keydown", { key: "Home" });
  assert.equal(tabs[0]!.getAttribute("aria-selected"), "true");
});

test("the bout: hundreds of bouts in both roles", () => {
  const p = open(0);
  for (const role of ["0", "1"]) {
    change(p, 0, role);
    let seen = 0;
    for (let k = 0; k < 400; k++) {
      inside(p, "bout");
      const b = p.all((e) => e.tagName === "BUTTON");
      assert.ok(b.length >= 1);
      if (b.length > 1) seen++;
      b[Math.floor(Math.random() * b.length)]!.click();
    }
    assert.ok(seen > 100);
    assert.match(p.textContent, /Your habits, if read, would cost each bout0\.\d\d\d/);
  }
  for (const f of keys) f({ key: "1", target: null });
});

test("the lesson converges on both games and all methods", () => {
  const p = open(1);
  for (const game of ["kuhn", "fleuret"]) {
    change(p, 0, game);
    for (const m of ["cfr", "linear", "cfr+"]) {
      change(p, 1, m);
      inside(p, "lesson");
      press(p, "Step");
      for (let k = 0; k < 40; k++) press(p, "Ten steps");
      inside(p, "lesson");
      const nc = Number(/NashConv ([\d.e+-]+)/.exec(p.textContent)![1]);
      assert.ok(nc < 0.1, `${game} ${m} ${nc}`);
      for (let d = 0; d < (game === "kuhn" ? 6 : 12); d++) {
        change(p, 2, String(d));
        inside(p, "lesson");
      }
      const stem = p.all((e) => e.getAttribute("data-info") !== null).at(-1)!;
      stem.fire("keydown", { key: "Enter" });
      inside(p, "lesson");
    }
  }
  press(p, "Run");
  for (let k = 0; k < 30; k++) timers[0]?.();
  inside(p, "lesson");
  press(p, "Pause");
});

test("the measures: presets, sizes, edits and random games", () => {
  const p = open(2);
  for (const n of ["Matching pennies", "Parry and lunge", "Two salutes", "Standoff", "Three lines", "Measure and tempo"]) {
    change(p, 0, n);
    inside(p, n);
    assert.match(p.textContent, /equilibri/);
  }
  for (const size of ["Two by two", "Three by three"]) {
    press(p, size);
    for (let k = 0; k < 60; k++) {
      press(p, "At random");
      inside(p, "measures");
      const f = p.querySelectorAll("input")[0]!;
      f.value = String(k % 5);
      f.fire("input");
      f.value = "";
      f.fire("input");
      inside(p, "measures");
    }
  }
});

test("the pairing plays to a stable end at every size", () => {
  const p = open(3);
  for (const n of ["3", "4", "5", "6"]) {
    change(p, 0, n);
    for (const who of ["p", "m"]) {
      change(p, 1, who);
      for (let k = 0; k < 12; k++) {
        press(p, "Next");
        inside(p, "pairing");
      }
      press(p, "Back");
      press(p, "To the end");
      assert.match(p.textContent, /Stable\./);
      press(p, "New preferences");
    }
  }
});

test("the hedge: games end, and the engine beats a careless cutter", () => {
  const p = open(4);
  let lost = 0;
  for (let game = 0; game < 30; game++) {
    change(p, 0, game % 2 ? "L" : "R");
    for (let move = 0; move < 60 && !/hedge is (yours|lost)/.test(p.textContent); move++) {
      inside(p, "hedge");
      const keep = p.all((e) => e.tagName === "BUTTON" && e.textContent.startsWith("Keep"));
      if (keep.length) keep[0]!.click();
      else {
        const stems = p.all((e) => e.getAttribute("class") === "stem");
        stems[Math.floor(Math.random() * stems.length)]!.fire("keydown", { key: " " });
      }
      for (const f of timers.splice(0)) f();
    }
    if (/hedge is lost/.test(p.textContent)) lost++;
    inside(p, "hedge");
  }
  assert.ok(lost > 5, `only ${lost} losses`);
  press(p, "Values shown");
  press(p, "New hedge");
  inside(p, "hedge");
});
