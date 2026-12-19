// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The looks' list in the phone apps (web/js/live/lookstore.js), as the desktop's (looksfetch::ListRetry): one that
// could not be fetched is asked again after 1, 2, 4 ... minutes, an hour at most, not only with the next round six
// hours later (the start screen's "New this week" stayed away that long); one that came stops it.
// Run: node --experimental-default-type=module --test test/web/

import assert from 'node:assert/strict';
import test, { mock } from 'node:test';

import { LookStore } from '../../web/js/live/lookstore.js';

function store() {
  const timers = [];
  const s = new LookStore({
    values: () => null,
    set: () => {},
    setTimeout: (fn, ms) => {
      const t = { fn, ms, cancelled: false };
      timers.push(t);
      return t;
    },
    clearTimeout: (t) => {
      t.cancelled = true;
    },
  });
  return { s, timers };
}

test('a list that failed is asked again after 1, 2, 4 ... minutes, an hour at most', async () => {
  mock.timers.enable({ apis: ['setTimeout'] });
  const warn = mock.method(console, 'warn', () => {});
  try {
    const { s, timers } = store();
    const minutes = [];
    for (let i = 0; i < 8; i++) {
      // no app answers: the call gives up after its 30 s
      const done = s.refreshStore();
      mock.timers.tick(30000);
      await done;
      minutes.push(timers.at(-1).ms / 60000);
    }
    assert.deepEqual(minutes, [1, 2, 4, 8, 16, 32, 60, 60]);
    assert.equal(timers.filter((t) => !t.cancelled).length, 1, 'one retry waiting at a time');
    assert.match(s.problem, /could not be listed/);
    assert.equal(warn.mock.callCount(), 8);
  } finally {
    mock.timers.reset();
    warn.mock.restore();
  }
});

test('the retry asks for the list as the schedule does (refreshDue)', () => {
  const { s, timers } = store();
  let asked = 0;
  s.refreshDue = async () => {
    asked++;
  };
  mock.method(console, 'warn', () => {});
  s.retryList();
  timers.at(-1).fn();
  assert.equal(asked, 1);
  assert.equal(s.retryTimer, null);
});
