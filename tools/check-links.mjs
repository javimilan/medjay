#!/usr/bin/env node
// Offline link check for the static website.
//
//   node tools/check-links.mjs [folder]      (default: web)
//
// Reads every .html and .css file in the folder and checks that each local
// reference (href, src, poster, srcset, CSS url()) points to a file that
// exists. External links (http, https, mailto, tel, data) are not fetched.
// Root-relative paths ("/marca") are resolved against the folder, with the
// same "pretty URL" rules as Cloudflare Pages: /marca -> marca.html,
// /docs/ -> docs/index.html. Exits with 1 if any reference is broken.

import { readFileSync, readdirSync, statSync, existsSync } from "node:fs";
import { join, dirname, resolve, relative, extname } from "node:path";

const root = resolve(process.argv[2] ?? "web");
if (!existsSync(root)) {
  console.error(`check-links: folder not found: ${root}`);
  process.exit(2);
}

function walk(dir) {
  const out = [];
  for (const name of readdirSync(dir)) {
    if (name === "node_modules" || name.startsWith(".")) continue;
    const p = join(dir, name);
    if (statSync(p).isDirectory()) out.push(...walk(p));
    else if ([".html", ".htm", ".css"].includes(extname(name).toLowerCase())) out.push(p);
  }
  return out;
}

const SKIP = /^(?:[a-z][a-z0-9+.-]*:|\/\/|#|\$\{|\{\{)/i;

function refs(file, text) {
  const found = [];
  if (extname(file).toLowerCase() === ".css") {
    for (const m of text.matchAll(/url\(\s*['"]?([^'")]+)['"]?\s*\)/g)) found.push(m[1]);
    return found;
  }
  // Drop scripts and comments: links built in JavaScript are not checked.
  const html = text
    .replace(/<!--[\s\S]*?-->/g, "")
    .replace(/<script\b[^>]*>[\s\S]*?<\/script>/gi, (s) => s.replace(/>[\s\S]*<\/script>/i, "></script>"));
  for (const m of html.matchAll(/\s(?:href|src|poster)\s*=\s*(?:"([^"]*)"|'([^']*)')/gi)) {
    found.push(m[1] ?? m[2]);
  }
  for (const m of html.matchAll(/\ssrcset\s*=\s*(?:"([^"]*)"|'([^']*)')/gi)) {
    for (const part of (m[1] ?? m[2]).split(",")) found.push(part.trim().split(/\s+/)[0]);
  }
  for (const m of html.matchAll(/url\(\s*['"]?([^'")]+)['"]?\s*\)/g)) found.push(m[1]);
  return found;
}

function exists(target) {
  if (existsSync(target) && statSync(target).isFile()) return true;
  if (existsSync(join(target, "index.html"))) return true;
  if (!extname(target) && existsSync(target + ".html")) return true;
  return false;
}

let checked = 0;
const broken = [];
for (const file of walk(root)) {
  const text = readFileSync(file, "utf8");
  for (const raw of refs(file, text)) {
    const ref = raw.trim();
    if (!ref || SKIP.test(ref)) continue;
    const path = decodeURIComponent(ref.split(/[?#]/)[0]);
    if (!path) continue;
    const target = path.startsWith("/") ? join(root, path) : resolve(dirname(file), path);
    checked++;
    if (!exists(target)) broken.push(`${relative(process.cwd(), file)}: ${ref}`);
  }
}

if (broken.length) {
  console.error(`check-links: ${broken.length} broken local reference(s) out of ${checked}:`);
  for (const b of broken) console.error(`  ${b}`);
  process.exit(1);
}
console.log(`check-links: ${checked} local references, all found`);
