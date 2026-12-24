"use strict";

const { test } = require("node:test");
const assert = require("node:assert/strict");
const { loadTypescriptTest } = require("./helpers/load_typescript_test");
const { optimizeCardImage } = loadTypescriptTest("src/webserver/application/card_image_optimizer.ts");

const file = new Blob(["source"], { type: "image/png" });
const options = { targetSize: 256, maxBytes: 45 * 1024, minimumQuality: 0.42 };

function canvasFixture(t, width, height, fullSize = 48000) {
  const draws = [], qualities = [], revoked = [];
  const context = { drawImage: (_image, ...rect) => draws.push(rect) };
  const canvas = {
    getContext: () => context,
    toBlob(callback, type, quality) {
      qualities.push(quality);
      callback(new Blob([new Uint8Array(Math.round(quality * fullSize))], { type }));
    },
  };
  t.mock.method(URL, "revokeObjectURL", url => revoked.push(url));
  t.mock.method(URL, "createObjectURL", () => "blob:input");
  global.Image = class {
    naturalWidth = width;
    naturalHeight = height;
    set src(_url) { queueMicrotask(() => this.onload()); }
  };
  global.document = { createElement: () => canvas };
  t.after(() => { delete global.Image; delete global.document; });
  return { draws, qualities, revoked, context };
}

test("card artwork crops the source centre and encodes the same pixels on every retry", async t => {
  const { draws, qualities, revoked } = canvasFixture(t, 1024, 512);
  const result = await optimizeCardImage(file, { ...options, maxBytes: 42000 });
  assert.deepEqual(draws, [[256, 0, 512, 512, 0, 0, 256, 256]]);
  assert.deepEqual(qualities, [0.92, 0.88, 0.83]);
  assert.equal(result.optimizedQuality, 0.83);
  assert.ok(result.size <= 42000);
  assert.deepEqual(revoked, ["blob:input"]);
});

test("near-limit JPEGs retain detail while very large ones skip a redundant encode", async t => {
  const { qualities } = canvasFixture(t, 800, 800, 52000);
  const near = await optimizeCardImage(file, options);
  assert.deepEqual(qualities, [0.92, 0.88]);
  assert.equal(near.optimizedQuality, 0.88);
  qualities.length = 0;
  await optimizeCardImage(file, { ...options, maxBytes: 38000 });
  assert.deepEqual(qualities, [0.92, 0.83, 0.8, 0.72]);
});

test("small pictures keep the compact decode size and stop at the minimum quality", async t => {
  const { draws, qualities } = canvasFixture(t, 160, 240);
  const result = await optimizeCardImage(file, options);
  assert.equal(result.optimizedWidth, 200);
  assert.deepEqual(draws, [[0, 40, 160, 160, 0, 0, 200, 200]]);
  assert.deepEqual(qualities, [0.92]);
  await assert.rejects(optimizeCardImage(file, { ...options, maxBytes: 1 }), /too large/);
  assert.equal(qualities.at(-1), options.minimumQuality);
});

test("a draw error rejects the upload and releases the original file", async t => {
  const { context, revoked } = canvasFixture(t, 800, 800);
  context.drawImage = () => { throw new Error("draw failed"); };
  await assert.rejects(optimizeCardImage(file, options), /draw failed/);
  assert.deepEqual(revoked, ["blob:input"]);
});
