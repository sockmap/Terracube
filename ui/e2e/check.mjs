import assert from "node:assert/strict";
import { mkdir } from "node:fs/promises";
import { resolve } from "node:path";
import { pathToFileURL } from "node:url";
import { chromium } from "playwright-core";

const [report, output = "e2e/output"] = process.argv.slice(2);
assert.ok(report, "Give the path of a report made with --duplicates and --baseline");
await mkdir(output, { recursive: true });
const browser = await chromium.launch({ channel: "msedge", headless: true });

async function open(address, width, height) {
  const page = await browser.newPage({ viewport: { width, height }, reducedMotion: "reduce" });
  const problems = [];
  page.on("console", (message) => ["error", "warning"].includes(message.type()) && problems.push(message.text()));
  page.on("pageerror", (error) => problems.push(error.message));
  page.on("request", (request) => /^https?:/.test(request.url()) && problems.push(request.url()));
  await page.goto(address);
  return { page, problems };
}

try {
  const address = pathToFileURL(resolve(report)).href;
  for (const [name, width, height] of [["desktop", 1280, 1000], ["mobile", 390, 844]]) {
    const { page, problems } = await open(address, width, height);
    const cells = page.locator("[data-node]");
    await cells.first().waitFor();
    assert.ok((await cells.count()) > 5);
    const overflow = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth);
    assert.ok(overflow <= 0, `${name} is ${overflow}px too wide`);
    await page.screenshot({ path: `${output}/${name}.png`, fullPage: true });

    const start = await cells.first().getAttribute("data-node");
    await cells.first().focus();
    await page.keyboard.press("ArrowRight");
    await page.keyboard.press("ArrowDown");
    assert.notEqual(await page.evaluate(() => document.activeElement?.getAttribute("data-node")), start);
    await cells.first().focus();
    await page.keyboard.press("Enter");
    const trail = page.getByRole("navigation", { name: "Folder" }).getByRole("button");
    assert.equal(await trail.count(), 2);
    await cells.first().focus();
    await page.keyboard.press("Escape");
    assert.equal(await trail.count(), 1);

    await page.getByLabel("Colour by").selectOption({ label: "Video" });
    for (const label of ["Largest files", "File types", "Age", /Not read/, "Duplicates", "Growth"]) {
      await page.getByRole("navigation", { name: "Details" }).getByRole("button", { name: label }).click();
      const wide = await page.evaluate(() => document.documentElement.scrollWidth - window.innerWidth);
      assert.ok(wide <= 0, `${label} is ${wide}px too wide on ${name}`);
    }
    await page.screenshot({ path: `${output}/${name}-growth.png`, fullPage: true });
    assert.deepEqual(problems, []);
    await page.close();
  }
  const { page, problems } = await open(pathToFileURL(resolve("dist/index.html")).href, 390, 844);
  await page.getByRole("heading", { name: "No scan in this page" }).waitFor();
  assert.deepEqual(problems, []);
  process.stdout.write("Report checks passed\n");
} finally {
  await browser.close();
}
