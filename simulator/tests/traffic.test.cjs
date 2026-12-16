const assert = require("node:assert/strict");
const path = require("node:path");
const test = require("node:test");
const { chromium } = require("playwright");

const simulator = path.resolve(__dirname, "..");
const origin = "http://flightdesk.test:4173";
const assets = new Map([
  ["/live", "index.html"],
  ["/app.js", "app.js"],
  ["/styles.css", "styles.css"],
]);

test("le radar distingue trafic réel, absence de trafic et panne", async (t) => {
  const browser = await chromium.launch();
  t.after(() => browser.close());
  const page = await browser.newPage({ serviceWorkers: "block" });
  let traffic;

  await page.route("**/*", async (route) => {
    const url = new URL(route.request().url());
    if (url.origin !== origin) return route.abort();
    if (url.pathname === "/api/traffic") return route.fulfill(traffic);
    const asset = assets.get(url.pathname);
    if (!asset) return route.abort();
    return route.fulfill({ path: path.join(simulator, asset) });
  });

  async function openRadar(response, summary) {
    traffic = response;
    await page.goto(`${origin}/live`);
    await page.waitForFunction(
      (text) => document.getElementById("traffic-summary").textContent.includes(text),
      summary,
    );
    return {
      source: await page.locator("#mode-label").textContent(),
      count: Number(await page.locator("#aircraft-count").textContent()),
    };
  }

  await t.test("une réponse live affiche les avions reçus", async () => {
    const aircraft = ["abc123", "TEST01", "Suisse", null, null, 6.63, 46.52, 3000, false, 150];
    const display = await openRadar({ json: { states: [aircraft] } }, "1 avion(s) live");
    assert.deepEqual(display, { source: "OpenSky", count: 1 });
  });

  await t.test("une réponse live vide affiche zéro avion en mode OpenSky", async () => {
    for (const states of [[], null]) {
      const display = await openRadar({ json: { states } }, "0 avion(s) live");
      assert.deepEqual(display, { source: "OpenSky", count: 0 });
    }
  });

  await t.test("une panne revient au trafic de démonstration signalé", async () => {
    const display = await openRadar({ status: 502, json: { error: "Panne simulée" } }, "OpenSky indisponible");
    assert.equal(display.source, "Sim");
    assert.ok(display.count > 0);
  });
});
