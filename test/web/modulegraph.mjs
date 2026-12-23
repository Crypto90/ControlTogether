// SPDX-License-Identifier: LicenseRef-AGPL-3.0-only-OpenSSL
//
// Every page of web/ as a browser would load it, without running it (modules.test.mjs): each script
// parses, each module's imports are files that are there and names those files export, and the
// scripts, styles and icons a page names exist. Node's own module loader decides, not a look at the
// text: it is started with it (--experimental-vm-modules). Prints what is wrong as a JSON list.
//
//   node --experimental-vm-modules test/web/modulegraph.mjs web live/obs=gui/res/overlay
//
// After the folder comes what is only put into it when the apps are packed: its place there, and where it is here.

import fs from 'node:fs';
import path from 'node:path';
import vm from 'node:vm';

const web = path.resolve(process.argv[2]);
const packed = process.argv.slice(3).map((a) => a.split('=')).map(([to, from]) => [path.join(web, to), path.resolve(from)]);
const problems = new Set();

const files = fs.readdirSync(web, { recursive: true }).map(String).sort();
const under = (end) => files.filter((f) => f.endsWith(end)).map((f) => path.join(web, f));
const nameOf = (file) => path.relative(path.dirname(web), file).split(path.sep).join('/');
const there = (file) => fs.existsSync(file) && fs.statSync(file).isFile();

/** The modules of one page, each once: what V8 makes of the text, with nothing run. */
function moduleOf(file, made) {
  if (!made.has(file)) {
    try {
      made.set(file, new vm.SourceTextModule(fs.readFileSync(file, 'utf8'), { identifier: file, importModuleDynamically: () => {} }));
    } catch (e) {
      throw new Error(`${nameOf(file)}: does not parse: ${e.message}`);
    }
  }
  return made.get(file);
}

/** V8 says which name is missing where, but not who asked for it: the modules that have both in their text. */
function asked(message, made) {
  const [, specifier, name] = message.match(/^The requested module '([^']+)' .* export named '([^']+)'/) || [];
  if (!name) return '';
  const word = new RegExp(`\\b${name.replace(/\$/g, '\\$')}\\b`);
  const who = [...made.keys()].filter((file) => {
    const text = fs.readFileSync(file, 'utf8');
    return text.includes(`'${specifier}'`) && word.test(text);
  });
  return who.length ? `${who.map(nameOf).join(', ')}: ` : '';
}

const reached = new Set();
/** What a page starts with, and everything it imports: parsed, found, and every name there. */
async function link(entry) {
  const made = new Map();
  try {
    await moduleOf(entry, made).link((specifier, from) => {
      const file = path.resolve(path.dirname(from.identifier), specifier);
      if (!/^\.\.?\//.test(specifier) || !there(file)) throw new Error(`${nameOf(from.identifier)}: imports "${specifier}", which is not there`);
      return moduleOf(file, made);
    });
  } catch (e) {
    problems.add(asked(e.message, made) + e.message);
  }
  for (const file of made.keys()) reached.add(file);
}

function parses(file) {
  const text = fs.readFileSync(file, 'utf8');
  try {
    new vm.Script(text, { filename: file });
  } catch (e) {
    problems.add(`${nameOf(file)}: does not parse: ${e.message}`);
  }
}

// ---- the pages: 404.html is shown for addresses one folder down (/r/<name>)
for (const page of under('.html')) {
  const base = path.basename(page) === '404.html' ? path.join(web, 'r') : path.dirname(page);
  const text = fs.readFileSync(page, 'utf8').replace(/<!--[\s\S]*?-->/g, '');
  const fileOf = (address) => {
    const file = path.resolve(base, address.replace(/[?#].*$/, ''));
    for (const real of [file, ...packed.filter(([to]) => (file + path.sep).startsWith(to + path.sep)).map(([to, from]) => from + file.slice(to.length))]) {
      if (there(real)) return real;
    }
    problems.add(`${nameOf(page)}: names "${address}", which is not there`);
    return '';
  };
  for (const [, tag, attributes] of text.matchAll(/<(script|link)\b([^>]*)>/g)) {
    const at = Object.fromEntries([...attributes.matchAll(/([\w-]+)="([^"]*)"/g)].map((m) => [m[1], m[2]]));
    const address = tag === 'script' ? at.src : at.href;
    if (!address || /^[a-z]+:/.test(address)) continue;
    const file = fileOf(address);
    if (!file || tag === 'link') continue;
    if (at.type === 'module') await link(file);
    else parses(file);
    // js/live/obsshim.js loads the page's own style and scripts itself
    for (const more of (at['data-css'] || '').split(/\s+/).filter(Boolean)) fileOf(more);
    for (const more of (at['data-js'] || '').split(/\s+/).filter(Boolean).map(fileOf)) if (more) parses(more);
  }
}

// ---- the rest: modules no page starts with, and scripts that are no modules (push-sw.js, what goes into the
// stream's web pages); and the files a script finds by its own place
for (const file of under('.js')) {
  const text = fs.readFileSync(file, 'utf8');
  if (!reached.has(file)) {
    if (/^\s*(import|export)\b/m.test(text)) await link(file);
    else parses(file);
  }
  for (const [, address] of text.matchAll(/new URL\('(\.[^']+)', import\.meta\.url\)/g)) {
    if (!fs.existsSync(path.resolve(path.dirname(file), address))) problems.add(`${nameOf(file)}: names "${address}", which is not there`);
  }
}

console.log(JSON.stringify({ problems: [...problems], modules: reached.size }));
