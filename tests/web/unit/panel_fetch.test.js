const test = require('node:test');
const assert = require('node:assert/strict');
const { loadTypescriptTest } = require('./helpers/load_typescript_test');
const { createPanelFetch } = loadTypescriptTest('src/webserver/api/panel_fetch.ts');

const live = { origin: 'http://panel.local', search: '?other=1&events=1' };

test('only live editors serialize panel reads', () => {
  for (const search of ['', '?events=0', '?events=10']) {
    assert.equal(createPanelFetch(fetch, { ...live, search }), fetch);
  }
});

test('a live editor reuses one read socket through the end of each body', async () => {
  let stream;
  const body = new ReadableStream({ start(controller) { stream = controller; } });
  const calls = [];
  const read = createPanelFetch(async (url, init) => {
    calls.push([url, init]);
    return calls.length === 1 ? new Response(body) : new Response('ok');
  }, live);
  const options = { credentials: 'include', cache: 'no-store' };
  const first = read('/api/v1/config', options);
  const burst = ['/api/v1/identity', '/espcontrol/version', '/api/v1/clock-bar'];
  const pending = burst.map(path => read(path));
  const response = await first;
  stream.enqueue(new TextEncoder().encode('layout'));
  await new Promise(resolve => setImmediate(resolve));
  assert.deepEqual(calls, [['/api/v1/config', options]]);
  stream.close();
  await Promise.all(pending);
  assert.deepEqual(calls.slice(1).map(([path]) => path), burst);
  assert.equal(await response.text(), 'layout', 'the caller still owns the original response');
});

test('failed requests, unread HTTP errors and broken bodies release the next read', async () => {
  const read = createPanelFetch(async url => {
    if (url === '/offline') throw new Error('offline');
    if (url === '/missing') return new Response('missing', { status: 404 });
    if (url === '/broken') return new Response(new ReadableStream({
      start(controller) { controller.error(new Error('interrupted')); },
    }));
    return new Response('ready');
  }, live);
  const offline = read('/offline');
  const missing = read('/missing');
  const broken = read('/broken');
  const recovery = read('/next');
  await assert.rejects(offline, /offline/);
  assert.equal((await missing).status, 404);
  await assert.rejects((await broken).text(), /interrupted/);
  assert.equal(await (await recovery).text(), 'ready');
});

test('public downloads and panel writes do not wait for a live editor read', async () => {
  let finish;
  const read = createPanelFetch(async url => {
    if (url === '/busy') return new Promise(resolve => { finish = resolve; });
    return new Response('ok');
  }, live);
  const busy = read('/busy');
  await Promise.all([
    read(new URL('https://firmware.example/manifest.json')),
    read('/api/v1/config', { method: 'PUT' }),
    read(new Request(live.origin + '/update', { method: 'POST' })),
  ]);
  finish(new Response('done'));
  assert.equal(await (await busy).text(), 'done');
});
