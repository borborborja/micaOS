"use strict";

const assert = require("node:assert/strict");
const fs = require("node:fs");
const path = require("node:path");
const createSimulator = require("../../simulator/runtime.js");
const MicaDesign = require("../../sdk/mica.js");

const names = ["litoral", "brasa", "bosc", "orbita", "iris"];
const root = path.resolve(__dirname, "../..");

async function check() {
  const wasm = fs.readFileSync(path.join(root, "build/simulator/web.wasm"));
  const watch = await createSimulator(wasm, Date.UTC(2026, 11, 28, 22, 17) / 1000);
  watch.personalize(-1, -1, -1, 2);
  for (let i = 0; i < 12; ++i) watch.render(100);

  let now = 2000;
  for (const name of names) {
    const id = "aire_" + name;
    const source = fs.readFileSync(path.join(__dirname, id + ".micaface"), "utf8");
    const doc = JSON.parse(source);
    const program = MicaDesign.compile(source);
    assert.equal(program.id, id);
    assert.equal(program.kind, "face");
    assert.equal(doc.refresh, "minute");
    assert(program.size <= 12 * 1024);
    assert.equal(program.warnings.length, 0);
    new Uint8Array(watch.memory.buffer, watch.previewBuffer(), program.size).set(program.bytes);
    assert(watch.previewStart(program.size, now));

    // Llegim les posicions que ha calculat el motor, sense repetir les fórmules del disseny.
    const time = doc.layers.findIndex(l => l.text === "{time}" && l.fill === "hora");
    const date = doc.layers.findIndex(l => l.type === "image" && l.source === "dia");
    assert(time >= 0 && date >= 0);
    const positions = new Set();
    for (let minute = 0; minute < 1440; ++minute, now += 60000) {
      const label = id + " · minut " + minute;
      assert(watch.previewFrame(now, 0, minute * 60, 73, minute % 4), label);
      for (const [layer, action] of [[date, 3], [time, 4]]) {
        const x = watch.previewLayer(layer, 0);
        const y = watch.previewLayer(layer, 1);
        assert.equal(watch.previewLayer(layer, 2), 1, label);
        assert(Math.hypot(x - 233, y - 233) < 200, label);
        positions.add([layer, x, y].join("/"));
        assert.equal(watch.previewTap(x, y, now + action * 200), action, label);
      }
      assert.equal(watch.previewTap(2, 2, now + 1000), -1, label);
      if (minute % 60 === 17) {
        assert(watch.previewFrame(now + 1200, 1, minute * 60, 73, 3), label);
        for (const point of positions) {
          const [, x, y] = point.split("/").map(Number);
          assert.equal(watch.previewTap(x, y, now + 1500), -1, label);
        }
      }
    }
    assert.equal(positions.size, 5, "Dues posicions per a l’hora i tres per a la data");
    console.log(program.title, program.size, "B", program.crc, "· 1440 minuts i 24 vistes de repòs");
  }
}

check().catch(error => {
  console.error(error);
  process.exitCode = 1;
});
