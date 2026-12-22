'use strict';

// Mobile gate for the exit handler patch (see docs/PATCHES.md on the recipe
// branch). On a mobile build process.exit() stops the environment and
// returns from node_start() through node's full teardown, instead of calling
// libc exit() on the host app. The harness only writes PASS when node_start()
// returns 0, so this passes on a device only if that teardown completes with
// the kinds of work an app has in flight: a busy worker thread, an open TCP
// connection, a ref'd timer, a native addon and pending threadpool work.
// Unpatched, exit() reaches the harness's atexit fallback, which writes FAIL.

const common = require('../common');
const assert = require('assert');
const fs = require('fs');
const net = require('net');
const { Worker } = require('worker_threads');

if (process.env.NODE_MOBILE_ADDON && fs.existsSync(process.env.NODE_MOBILE_ADDON)) {
  const mod = { exports: {} };
  process.dlopen(mod, process.env.NODE_MOBILE_ADDON);
  assert.strictEqual(typeof mod.exports.crc_u32_napi, 'function');
}

const worker = new Worker(`
  const { parentPort } = require('worker_threads');
  parentPort.postMessage('running');
  for (;;) {}
`, { eval: true });

setInterval(() => {}, 1000);

const server = net.createServer((socket) => socket.on('data', () => {}));
server.listen(0, '127.0.0.1', common.mustCall(() => {
  const client = net.connect(server.address().port, '127.0.0.1');
  client.on('connect', common.mustCall(() => {
    worker.once('message', common.mustCall(() => {
      fs.readFile(__filename, () => {});
      process.exit(0);
    }));
  }));
}));
