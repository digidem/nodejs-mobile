'use strict';

// Mobile gate for the exit handler patch (see docs/PATCHES.md on the recipe
// branch): an uncaught exception reaches the same process exit handler as
// process.exit(), so on a mobile build it too must return from node_start()
// rather than call libc exit() on the host app. The 'exit' listener turns the
// fatal exit code into 0, which the harness scores PASS only if node_start()
// returned it. Unpatched, exit() reaches the harness's atexit fallback (FAIL).

require('../common');

let thrown = false;
process.on('exit', (code) => {
  process.exitCode = thrown && code === 1 ? 0 : 1;
});

setTimeout(() => {
  thrown = true;
  throw new Error('deliberately uncaught');
}, 1);
