import { expect, test } from "@playwright/test";

const plates = ["The Bout", "The Lesson", "The Measures", "The Pairing", "Cut the Hedge"];

for (const width of [375, 1024]) {
  test(`every plate draws at ${width}px with no sideways overflow or clipped words`, async ({ page }) => {
    const errors: string[] = [];
    page.on("pageerror", (e) => errors.push(String(e)));
    page.on("console", (m) => m.type() === "error" && errors.push(m.text()));
    await page.setViewportSize({ width, height: 800 });
    await page.goto("/");
    for (const name of plates) {
      await page.getByRole("tab", { name }).click();
      const panel = page.getByRole("tabpanel", { name });
      await expect(panel).toBeVisible();
      const svg = panel.locator("svg").first();
      const box = await svg.boundingBox();
      expect(box!.width).toBeGreaterThan(200);
      expect(box!.height).toBeGreaterThan(100);
      expect(await svg.locator("*").count()).toBeGreaterThan(5);
      expect(await page.evaluate(() => document.documentElement.scrollWidth - document.documentElement.clientWidth)).toBe(0);
      const clipped = await panel.evaluate((p) => [...p.querySelectorAll("button, td, th, h3")].filter((e) => e.scrollWidth > e.clientWidth + 1).map((e) => e.textContent));
      expect(clipped).toEqual([]);
    }
    expect(errors).toEqual([]);
  });
}

test("keyboard alone: tabs, a bout, a decision and a cut", async ({ page }) => {
  await page.goto("/");
  await page.getByRole("tab", { name: "The Bout" }).focus();
  await page.keyboard.press("1");
  await expect(page.getByText("the equilibrium plays")).toBeVisible();
  await page.keyboard.press("ArrowRight");
  await expect(page.getByRole("tabpanel", { name: "The Lesson" })).toBeVisible();
  await page.getByRole("button", { name: "Ten steps" }).press("Enter");
  await expect(page.getByText("10 iterations")).toBeVisible();
  await page.locator("[data-info]").last().press("Enter");
  await page.getByRole("tab", { name: "The Lesson" }).focus();
  await page.keyboard.press("End");
  const before = await page.getByRole("button", { name: /^Strand/ }).count();
  for (let k = 0; k < before; k++) {
    await page.getByRole("button", { name: /^Strand/ }).nth(k).press("Enter");
    const keep = page.getByRole("button", { name: /^Keep/ }).first();
    if (await keep.isVisible()) await keep.press("Enter");
    if ((await page.getByText("You cut strand").count()) > 0) break;
  }
  await expect(page.getByText(/cut strand/).first()).toBeVisible();
});

test("the measures report exact fractions for an edited game", async ({ page }) => {
  await page.goto("/#measures");
  await page.getByLabel("Row payoff at row 1, column 1").fill("3");
  await expect(page.getByText("1/2, 1/2")).toBeVisible();
  await expect(page.getByText("1/3, 2/3")).toBeVisible();
});
