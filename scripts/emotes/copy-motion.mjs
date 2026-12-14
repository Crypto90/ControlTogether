// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// The app moves its emotes and entrances with the page's own functions: web/js/emotemotion.js and
// web/js/entrancemotion.js are the ones to change, and this writes the app's copies
// (gui/src/qml/controls/), the same text without `export`, as QML libraries. The web tests fail
// while they differ.
//
//   node scripts/emotes/copy-motion.mjs
import { readFileSync, writeFileSync } from 'node:fs';

export function header(name) {
  return [
    `// GENERATED from web/js/${name} (the same text without \`export\`, as a QML library):`,
    '// change that file, then run: node scripts/emotes/copy-motion.mjs',
    '.pragma library',
    '',
    '',
  ].join('\n');
}
export const HEADER = header('emotemotion.js');

export function qmlCopy(source, name = 'emotemotion.js') {
  return header(name) + source.replace(/^export /gm, '');
}

export const FILES = ['emotemotion.js', 'entrancemotion.js'];

if (import.meta.url === `file://${process.argv[1]}`) {
  for (const name of FILES) {
    const web = new URL(`../../web/js/${name}`, import.meta.url);
    const app = new URL(`../../gui/src/qml/controls/${name}`, import.meta.url);
    writeFileSync(app, qmlCopy(readFileSync(web, 'utf8'), name));
  }
}
