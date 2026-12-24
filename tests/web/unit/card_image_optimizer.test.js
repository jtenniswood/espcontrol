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
  const createElement = () => ({
    getContext: () => context,
    toBlob(callback, type, quality) {
      qualities.push(quality);
      callback(new Blob([new Uint8Array(Math.round(quality * fullSize))], { type }));
    },
  });
  t.mock.method(URL, "revokeObjectURL", url => revoked.push(url));
  t.mock.method(URL, "createObjectURL", () => "blob:input");
  global.Image = class {
    naturalWidth = width;
    naturalHeight = height;
    set src(_url) { queueMicrotask(() => this.onload()); }
  };
  global.document = { createElement };
  t.after(() => { delete global.Image; delete global.document; delete global.createImageBitmap; });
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

test("a large portrait is decoded once, cropped at twice the target size and released before encoding", async t => {
  const { draws, qualities, revoked } = canvasFixture(t, 0, 0);
  const close = t.mock.fn(() => assert.deepEqual(qualities, []));
  global.createImageBitmap = t.mock.fn(async () => ({ width: 2304, height: 3072, close }));
  const result = await optimizeCardImage(file, { ...options, targetSize: 200 });
  assert.equal(global.createImageBitmap.mock.callCount(), 1);
  assert.equal(close.mock.callCount(), 1);
  assert.deepEqual(revoked, []);
  assert.deepEqual(draws, [[0, 384, 2304, 2304, 0, 0, 400, 400], [0, 0, 400, 400, 0, 0, 200, 200]]);
  assert.equal(result.optimizedWidth, 200);
  assert.deepEqual(qualities, [0.92]);
});

test("bitmap draw failures release the source and unsupported formats use the image fallback", async t => {
  const { context, revoked } = canvasFixture(t, 320, 240);
  const close = t.mock.fn();
  global.createImageBitmap = async () => ({ width: 320, height: 240, close });
  const draw = context.drawImage;
  context.drawImage = () => { throw new Error("draw failed"); };
  await assert.rejects(optimizeCardImage(file, options), /draw failed/);
  assert.equal(close.mock.callCount(), 1);
  assert.deepEqual(revoked, []);
  context.drawImage = draw;
  global.createImageBitmap = async () => { throw new Error("unsupported"); };
  const result = await optimizeCardImage(file, options);
  assert.equal(result.optimizedHeight, 200);
  assert.deepEqual(revoked, ["blob:input"]);
});
