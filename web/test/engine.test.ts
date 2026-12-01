// The page's engine against fixtures produced by the C++ engine.
import assert from "node:assert/strict";
import { readFileSync } from "node:fs";
import test from "node:test";
import { fleuret, kuhn, type Plan } from "../src/data/games.ts";
import { Cfr, type Variant } from "../src/engine/cfr.ts";
import { cuts, Hedge, Pool } from "../src/engine/cgt.ts";
import { bestResponse, Game, nashConv, nodeValues, uniform } from "../src/engine/game.ts";
import { blockingPairs, galeShapley } from "../src/engine/match.ts";
import { equilibria } from "../src/engine/matrix.ts";

const fix = JSON.parse(readFileSync(new URL("./fixtures.json", import.meta.url), "utf8"));
const games = { kuhn: new Game(kuhn), fleuret: new Game(fleuret) };

function fromPlan(g: Game, plan: Plan): Float64Array {
  const s = new Float64Array(g.size);
  g.infos.forEach((x, i) => x.actions.forEach((a, k) => (s[g.at(i) + k] = plan[g.players[x.player]!]![x.label]![a]!)));
  return s;
}

for (const [name, g] of Object.entries(games)) {
  const f = fix.games[name];
  test(`${name}: values, best responses and uniform play match the C++ engine`, () => {
    const eq = fromPlan(g, f.equilibrium);
    assert.ok(Math.abs(nodeValues(g, eq, 0)[0]! - f.value) < 1e-9);
    assert.ok(Math.abs(nashConv(g, eq)) < 1e-9);
    assert.ok(Math.abs(bestResponse(g, eq, 0).value - f.value) < 1e-9);
    assert.ok(Math.abs(nashConv(g, uniform(g)) - f.uniform_nash_conv) < 1e-9);
  });
  for (const v of ["cfr", "cfr+", "linear"] as Variant[])
    test(`${name}: ${v} reproduces the C++ iterates`, () => {
      const c = new Cfr(g, v);
      c.step(60);
      const avg = c.average(), want = fromPlan(g, f.cfr[v].strategy);
      for (let k = 0; k < avg.length; k++) assert.ok(Math.abs(avg[k]! - want[k]!) < 1e-9, `${k}: ${avg[k]} ${want[k]}`);
      assert.ok(Math.abs(nashConv(g, avg) - f.cfr[v].nash_conv) < 1e-9);
      c.step(2000);
      assert.ok(nashConv(g, c.average()) < 0.01);
    });
}

test("equilibria of random matrices are the exact sets found in C++", () => {
  assert.ok(fix.matrices.length > 40);
  for (const m of fix.matrices) {
    const got = equilibria(m.a, m.b).map((e) => JSON.stringify([e.x.map(String), e.y.map(String)])).sort();
    const want = m.equilibria.map((e: unknown) => JSON.stringify(e)).sort();
    assert.deepEqual(got, want);
  }
});

test("quickset values, outcomes, means and temperatures", () => {
  const h = new Hedge();
  const num = (s: string): number => {
    const [n, d] = s.split("/").map(Number);
    return n! / (d ?? 1);
  };
  for (const [s, [value, outcome, mean, temp]] of Object.entries(fix.quickset as Record<string, string[]>)) {
    const g = h.value(s), t = h.pool.thermograph(g);
    assert.equal(h.pool.outcome(g), outcome, s);
    assert.equal(t.mean, num(mean!), s);
    assert.equal(t.temperature, num(temp!), s);
    if (!/[{]/.test(value!)) assert.equal(h.pool.name(g), value, s); // option order inside braces may differ
  }
});

test("the hedge opponent wins every position it can win", () => {
  const h = new Hedge();
  const wins = (parts: string[], left: boolean): boolean =>
    parts.some((p, k) => cuts(p, left).some((c) => !wins([...parts.slice(0, k), c.to, ...parts.slice(k + 1)], !left)));
  for (const parts of [["LRN", "RL"], ["NN", "LR"], ["LLR", "RRL"], ["LNR", "N"], ["R", "L", "N"], ["LRLR"], ["NRL", "LNN"]])
    for (const left of [true, false]) {
      const r = h.reply(parts, left);
      assert.equal(r?.winning ?? false, wins(parts, left), `${parts} ${left}`);
      if (r?.winning) assert.ok(!wins([...parts.slice(0, r.strand), r.cut.to, ...parts.slice(r.strand + 1)], !left));
    }
});

test("pool arithmetic", () => {
  const p = new Pool();
  assert.equal(p.add(p.number(0.5), p.number(-0.75)), p.number(-0.25));
  assert.equal(p.add(p.nimber(2), p.nimber(3)), p.nimber(1));
  assert.equal(p.name(p.make([p.number(1)], [p.number(-1)])), "+-1");
  assert.equal(p.name(p.make([0], [p.nimber(1)])), "^");
  assert.equal(p.make([p.number(-1)], [p.number(1)]), 0);
});

test("deferred acceptance reproduces the C++ proposal log", () => {
  for (const m of fix.matchings) {
    const r = galeShapley(m.proposers, m.receivers);
    assert.deepEqual(r.match, m.match);
    assert.deepEqual(r.steps, m.proposals);
    assert.deepEqual(blockingPairs(m.proposers, m.receivers, r.match), []);
  }
});
