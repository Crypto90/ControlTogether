// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The page names the same version as the app (web/js/version.js and PSRPT_VERSION_* in the
// top-level CMakeLists.txt): a release that changes one changes the other.
// Run: node --test test/web

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';

import { VERSION } from '../../web/js/version.js';

test('the page names the version of the app it belongs to', () => {
  const cmake = readFileSync(new URL('../../CMakeLists.txt', import.meta.url), 'utf8');
  const part = (name) => {
    const m = new RegExp(`set\\(PSRPT_VERSION_${name} (\\d+)\\)`).exec(cmake);
    assert.ok(m, `PSRPT_VERSION_${name} in CMakeLists.txt`);
    return m[1];
  };
  assert.equal(VERSION, `${part('MAJOR')}.${part('MINOR')}.${part('PATCH')}`);
});
