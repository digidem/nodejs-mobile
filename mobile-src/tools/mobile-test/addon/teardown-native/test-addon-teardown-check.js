'use strict';
// Runs after test-addon-teardown.js and checks the marker it left: the exit
// event fired once and every clean-up step ran during node's teardown.
const assert = require('assert');
const fs = require('fs');
const path = require('path');

const marker = path.join(path.dirname(process.env.NODE_MOBILE_ADDON),
                         'teardown-marker.txt');
const lines = fs.readFileSync(marker, 'utf8').trim().split('\n');
console.log(`TEARDOWN_MARKER ${lines.join(', ')}`);
for (const step of ['started', 'exit-event', 'work-complete status=0',
                    'env-cleanup', 'async-cleanup', 'tsfn-finalized']) {
  assert.strictEqual(lines.filter((l) => l === step).length, 1,
                     `expected "${step}" exactly once in the marker`);
}
assert.strictEqual(lines[0], 'started');
assert.strictEqual(lines[1], 'exit-event');
