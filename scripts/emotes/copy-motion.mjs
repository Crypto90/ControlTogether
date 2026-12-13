// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app moves its emotes with the page's own functions: web/js/emotemotion.js is the one to
// change, and this writes the app's copy (gui/src/qml/controls/emotemotion.js), the same text
// without `export`, as a QML library. test/web/emotes.test.mjs fails while the two differ.
//
//   node scripts/emotes/copy-motion.mjs
import { readFileSync, writeFileSync } from 'node:fs';

export const HEADER = [
  '// GENERATED from web/js/emotemotion.js (the same text without `export`, as a QML library):',
  '// change that file, then run: node scripts/emotes/copy-motion.mjs',
  '.pragma library',
  '',
  '',
].join('\n');

export function qmlCopy(source) {
  return HEADER + source.replace(/^export /gm, '');
}

if (import.meta.url === `file://${process.argv[1]}`) {
  const web = new URL('../../web/js/emotemotion.js', import.meta.url);
  const app = new URL('../../gui/src/qml/controls/emotemotion.js', import.meta.url);
  writeFileSync(app, qmlCopy(readFileSync(web, 'utf8')));
}
