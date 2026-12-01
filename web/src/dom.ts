// Small helpers for building HTML and SVG.
type Attrs = Readonly<Record<string, string | number | boolean>>;
type Child = Node | string;

export function h<K extends keyof HTMLElementTagNameMap>(tag: K, attrs: Attrs = {}, ...kids: Child[]): HTMLElementTagNameMap[K] {
  const e = document.createElement(tag);
  apply(e, attrs);
  e.append(...kids);
  return e;
}
export function s<K extends keyof SVGElementTagNameMap>(tag: K, attrs: Attrs = {}, ...kids: Child[]): SVGElementTagNameMap[K] {
  const e = document.createElementNS("http://www.w3.org/2000/svg", tag);
  apply(e, attrs);
  e.append(...kids);
  return e;
}
function apply(e: Element, attrs: Attrs): void {
  for (const [k, v] of Object.entries(attrs)) {
    if (v === false) continue;
    e.setAttribute(k, v === true ? "" : String(v));
  }
}
export function button(label: string, run: () => void, attrs: Attrs = {}): HTMLButtonElement {
  const b = h("button", { class: "act", type: "button", ...attrs }, label);
  b.addEventListener("click", run);
  return b;
}
export function picker(label: string, options: readonly (readonly [string, string])[], run: (v: string) => void): HTMLLabelElement {
  const sel = h("select", {}, ...options.map(([v, t]) => h("option", { value: v }, t)));
  sel.addEventListener("change", () => run(sel.value));
  return h("label", {}, `${label} `, sel);
}
export function stage(w: number, height: number, label: string): SVGSVGElement {
  return s("svg", { viewBox: `0 0 ${w} ${height}`, role: "img", "aria-label": label, "font-family": "Georgia, serif" });
}
export function text(x: number, y: number, value: string, size = 14, anchor = "middle", fill = "#2b2118"): SVGTextElement {
  return s("text", { x, y, "font-size": size, "text-anchor": anchor, fill }, value);
}
export function line(x1: number, y1: number, x2: number, y2: number, stroke = "#2b2118", width = 1): SVGLineElement {
  return s("line", { x1, y1, x2, y2, stroke, "stroke-width": width, "stroke-linecap": "round" });
}
export function path(d: string, stroke: string, width: number, fill = "none"): SVGPathElement {
  return s("path", { d, stroke, "stroke-width": width, fill, "stroke-linejoin": "round", "stroke-linecap": "round" });
}
/** Parallel hatching clipped to nothing: an engraver's shadow line set. */
export function hatch(x: number, y: number, w: number, height: number, gap: number, slope = 0.6): SVGPathElement {
  let d = "";
  for (let t = -height * slope; t < w; t += gap) {
    const x0 = Math.max(0, t), y0 = t < 0 ? -t / slope : 0;
    const x1 = Math.min(w, t + height * slope), y1 = (x1 - t) / slope;
    d += `M${(x + x0).toFixed(1)} ${(y + y0).toFixed(1)}L${(x + x1).toFixed(1)} ${(y + Math.min(height, y1)).toFixed(1)}`;
  }
  return path(d, "#2b2118", 0.5);
}
/** Redraws, then returns the keyboard to the new content if it was inside. */
export function keepFocus(box: HTMLElement, draw: () => void, next: () => Element | null): void {
  const had = box.contains(document.activeElement);
  draw();
  const to = had ? next() : null;
  if (to instanceof HTMLElement || to instanceof SVGElement) to.focus();
}
export function say(box: HTMLElement, ...parts: Child[]): void {
  box.replaceChildren(...parts);
}
export const strong = (t: string): HTMLElement => h("strong", {}, t);
export const signed = (x: number, digits = 2): string => (Math.abs(x) < 0.5 * 10 ** -digits ? "0" : `${x > 0 ? "+" : "−"}${Math.abs(x).toFixed(digits).replace(/\.?0+$/, "")}`);
export interface View {
  readonly id: string;
  readonly numeral: string;
  readonly title: string;
  readonly lead: string;
  build(root: HTMLElement): void;
}
