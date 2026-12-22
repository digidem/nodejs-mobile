'use strict';
// process.exit() with an addon's clean-up hooks, a UDP handle, threadpool work
// and a native thread all live. The harness writes PASS only if node_start()
// returns 0; the gate script then checks teardown-marker.txt for the hooks.
const fs = require('fs');
const path = require('path');

const dir = path.dirname(process.env.NODE_MOBILE_ADDON);
const marker = path.join(dir, 'teardown-marker.txt');
fs.rmSync(marker, { force: true });

const mod = { exports: {} };
process.dlopen(mod, path.join(dir, 'teardownnative.node'));
mod.exports.start(marker);
process.on('exit', () => fs.appendFileSync(marker, 'exit-event\n'));
// The threadpool work sleeps 500 ms, so it is still running at exit.
setTimeout(() => process.exit(0), 100);
