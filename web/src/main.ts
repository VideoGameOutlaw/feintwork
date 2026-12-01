import { h, s, line, path } from "./dom.ts";
import type { View } from "./dom.ts";
import { bout } from "./views/bout.ts";
import { hedge } from "./views/hedge.ts";
import { lesson } from "./views/lesson.ts";
import { measures } from "./views/measures.ts";
import { pairing } from "./views/pairing.ts";

const views: readonly View[] = [bout, lesson, measures, pairing, hedge];

function emblem(): SVGSVGElement {
  // The fencing master's circle: a circle, its square and every chord of 16.
  const svg = s("svg", { viewBox: "0 0 200 200" });
  const pt = (k: number, r: number): [number, number] => [100 + r * Math.cos((k * Math.PI) / 8), 100 + r * Math.sin((k * Math.PI) / 8)];
  for (const r of [94, 90, 60, 30]) svg.append(s("circle", { cx: 100, cy: 100, r, fill: "none", stroke: "#2b2118", "stroke-width": r === 94 ? 2 : 0.8 }));
  let d = "";
  for (let a = 0; a < 16; a++)
    for (let b = a + 1; b < 16; b++) {
      if ((b - a) % 3 !== 0 && b - a !== 8) continue;
      const [x1, y1] = pt(a, 90), [x2, y2] = pt(b, 90);
      d += `M${x1.toFixed(1)} ${y1.toFixed(1)}L${x2.toFixed(1)} ${y2.toFixed(1)}`;
    }
  svg.append(path(d, "#2b2118", 0.35));
  svg.append(line(26, 172, 176, 30, "#8a2b1c", 2.4), line(174, 172, 24, 30, "#23476b", 2.4));
  for (const [x, y, c] of [[44, 155, "#8a2b1c"], [156, 155, "#23476b"]] as const)
    svg.append(s("circle", { cx: x, cy: y, r: 11, fill: "#faf4e6", stroke: c, "stroke-width": 2.4 }));
  return svg;
}

function start(): void {
  document.getElementById("circle")!.append(emblem());
  const tabs = document.getElementById("tabs")!, plates = document.getElementById("plates")!;
  const buttons: HTMLButtonElement[] = [], panels: HTMLElement[] = [];
  const built = new Set<number>();
  const show = (k: number, focus: boolean): void => {
    buttons.forEach((b, i) => {
      b.setAttribute("aria-selected", String(i === k));
      b.tabIndex = i === k ? 0 : -1;
    });
    panels.forEach((p, i) => (p.hidden = i !== k));
    if (!built.has(k)) {
      built.add(k);
      views[k]!.build(panels[k]!);
    }
    if (focus) {
      buttons[k]!.focus();
      history.replaceState(null, "", `#${views[k]!.id}`);
    }
  };
  views.forEach((v, k) => {
    const b = h("button", { role: "tab", type: "button", id: `tab-${v.id}`, "aria-controls": `panel-${v.id}` }, h("small", {}, `Plate ${v.numeral}`), v.title);
    b.addEventListener("click", () => show(k, true));
    b.addEventListener("keydown", (e) => {
      const move = { ArrowRight: 1, ArrowLeft: -1 }[e.key];
      const to = move ? (k + move + views.length) % views.length : e.key === "Home" ? 0 : e.key === "End" ? views.length - 1 : -1;
      if (to < 0) return;
      e.preventDefault();
      show(to, true);
    });
    buttons.push(b);
    const p = h("section", { class: "plate", role: "tabpanel", id: `panel-${v.id}`, "aria-labelledby": `tab-${v.id}` }, h("h2", {}, v.title), h("p", { class: "lead" }, v.lead));
    panels.push(p);
  });
  tabs.append(...buttons);
  plates.append(...panels);
  const want = views.findIndex((v) => `#${v.id}` === location.hash);
  show(Math.max(0, want), false);
}

start();
