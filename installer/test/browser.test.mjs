import assert from "node:assert/strict";
import { readFile } from "node:fs/promises";
import { createServer } from "node:http";
import { after, before, test } from "node:test";
import { fileURLToPath } from "node:url";
import { build } from "esbuild";
import { chromium } from "playwright-core";

const site = new URL("../../build/installer/", import.meta.url);
const app = fileURLToPath(new URL("../app.js", import.meta.url));
const expected = [0x0, 0x8000, 0xe000, 0x10000];
let browser, server, origin, mockBundle;

before(async () => {
  const result = await build({
    entryPoints: [app],
    bundle: true,
    format: "esm",
    write: false,
    plugins: [{
      name: "serial-loader-fixture",
      setup(builder) {
        builder.onResolve({ filter: /^esptool-js$/ }, () => ({ path: "test-loader", namespace: "fixture" }));
        builder.onLoad({ filter: /.*/, namespace: "fixture" }, () => ({ contents: `
          export class Transport {
            constructor(device) { this.device = device; }
            async disconnect() { window.log.closed = true; }
          }
          export class ESPLoader {
            async main() { this.chip = { CHIP_NAME: 'ESP32-S3' }; }
            async detectFlashSize() { return window.scenario === 'small-flash' ? '16MB' : '32MB'; }
            async writeFlash(options) {
              window.log.writes = options.fileArray.map(file => file.address);
              window.log.fullErase = options.eraseAll;
              window.log.md5 = options.calculateMD5Hash(new Uint8Array());
              options.reportProgress(0, 1, 1);
            }
            async after() { window.log.reset = true; }
          }
        ` }));
      },
    }],
  });
  mockBundle = result.outputFiles[0].text;
  server = createServer(async (request, response) => {
    const path = new URL(request.url, "http://localhost").pathname;
    if (!/^\/[\w.-]*$/.test(path)) { response.writeHead(404).end(); return; }
    const name = path === "/" ? "index.html" : path.slice(1);
    const types = { html: "text/html", css: "text/css", js: "application/javascript", json: "application/json", png: "image/png" };
    try {
      const content = await readFile(new URL(name, site));
      response.writeHead(200, { "Content-Type": types[name.split(".").at(-1)] ?? "application/octet-stream" });
      response.end(content);
    } catch { response.writeHead(404).end(); }
  });
  await new Promise((resolve) => server.listen(0, "127.0.0.1", resolve));
  origin = `http://127.0.0.1:${server.address().port}/`;
  browser = await chromium.launch({ executablePath: process.env.CHROME_BIN || undefined });
});

after(async () => {
  if (browser) await browser.close();
  if (server) await new Promise((resolve) => server.close(resolve));
});

async function run(scenario, check) {
  const page = await browser.newPage({ viewport: { width: 390, height: 844 } });
  try {
    await page.addInitScript((name) => {
      window.scenario = name;
      window.log = {};
      Object.defineProperty(navigator, "serial", { value: {
        async requestPort(options) {
          window.log.filters = options.filters;
          if (window.scenario === "cancel") throw new DOMException("No port selected", "NotFoundError");
          return { readable: true };
        },
      } });
    }, scenario);
    await page.route("**/app.js", (route) => route.fulfill({ contentType: "application/javascript", body: mockBundle }));
    if (scenario === "corrupt") await page.route("**/firmware.bin", (route) => route.fulfill({ body: "changed" }));
    await page.goto(origin);
    const button = page.getByRole("button", { name: "Connecta per USB" });
    if (scenario === "music") await page.getByRole("checkbox").check();
    await button.click();
    await page.waitForFunction(() => !document.querySelector("#install").disabled);
    await check(await page.evaluate(() => window.log), page);
  } finally { await page.close(); }
}

test("updates the firmware through the native USB port without erasing user data", async () => {
  await run("update", async (log, page) => {
    assert.deepEqual(log.filters, [{ usbVendorId: 0x303a, usbProductId: 0x1001 }]);
    assert.deepEqual(log.writes, expected);
    assert.equal(log.fullErase, false);
    assert.equal(log.md5, "d41d8cd98f00b204e9800998ecf8427e");
    assert.equal(log.reset && log.closed, true);
    assert.match(await page.getByRole("status").textContent(), /instal·lat i verificat/);
    assert.equal(await page.evaluate(() => document.documentElement.scrollWidth <= innerWidth), true);
  });
});

test("adds the music region only when selected", async () => {
  await run("music", (log) => assert.deepEqual(log.writes, [...expected, 0x910000]));
});

for (const [scenario, message] of [["small-flash", /32 MB/], ["corrupt", /està malmès/], ["cancel", /seleccionat cap port/]]) {
  test(`${scenario} does not write flash`, async () => {
    await run(scenario, async (log, page) => {
      assert.equal(log.writes, undefined);
      assert.match(await page.getByRole("status").textContent(), message);
    });
  });
}
