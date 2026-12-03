// Unwrap hard-wrapped paragraphs and list items in a markdown file (dev.to turns single newlines
// into line breaks). Front matter, code fences, headings, quotes, tables and rules stay as they are.
// node scripts/unwrap-md.mjs <file.md>
import { readFileSync, writeFileSync } from 'node:fs';
const file = process.argv[2];
const src = readFileSync(file, 'utf8').replace(/\r\n/g, '\n').split('\n');
const out = [];
let fm = src[0] === '---' ? 1 : 0, fence = false, joins = 0;
const block = (l) => /^(#|>|\||---|```|- |\* |\d+\. )/.test(l);
for (let k = 0; k < src.length; k++) {
  const l = src[k];
  if (fm) { out.push(l); if (k > 0 && l === '---') fm = 0; continue; }
  if (l.startsWith('```')) { fence = !fence; out.push(l); continue; }
  if (fence) { out.push(l); continue; }
  const prev = out[out.length - 1];
  const prevOpen = prev !== undefined && prev.trim() !== '' && !/^(#|>|\||---|```)/.test(prev);
  if (prevOpen && l.trim() !== '' && !block(l)) { out[out.length - 1] = prev.replace(/\s+$/, '') + ' ' + l.trim(); joins++; }
  else out.push(l);
}
writeFileSync(file, out.join('\n'));
console.log(file, 'joined', joins, 'lines');
