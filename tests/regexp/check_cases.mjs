// Confirms the source=ecma rows of cases.tsv with Node's RegExp, which
// implements ECMAScript independently of RegExp.dll's std::wregex.
//   node tests/regexp/check_cases.mjs tests/regexp/cases.tsv
// Exits 0 if every ecma row agrees, 1 if one differs, 2 on a malformed file or one
// without ecma rows. For pinned rows it only counts how many Node would disagree with.

import { readFileSync } from "node:fs";

const unescape = (cell, where) =>
  cell.replace(/%([0-9A-Fa-f]{2})/g, (all, hex) => {
    const c = hex.toUpperCase();
    if (c === "09") return "\t";
    if (c === "0A") return "\n";
    if (c === "25") return "%";
    console.error(`${where}: unknown escape ${all}`);
    process.exit(2);
  });

const path = process.argv[2];
if (!path) {
  console.error("usage: node check_cases.mjs cases.tsv");
  process.exit(2);
}

let checked = 0, pinned = 0, pinnedDiffer = 0, failed = 0;
readFileSync(path, "utf8").split("\n").forEach((line, i) => {
  line = line.replace(/\r$/, "");
  if (line === "" || line.startsWith("#")) return;
  const where = `${path}:${i + 1}`;
  const cells = line.split("\t");
  const [kind, source] = cells;
  if (cells.length < 5 || !["match", "split"].includes(kind) || !["ecma", "pinned"].includes(source)) {
    console.error(`${where}: malformed row`);
    process.exit(2);
  }
  const pattern = unescape(cells[2], where);
  const subject = unescape(cells[3], where);
  let m = null;
  try {
    m = new RegExp(pattern, "i").exec(subject);
  } catch {
    // an invalid pattern counts as no match
  }

  let expected, actual;
  if (kind === "match") {
    if (cells.length !== 5) { console.error(`${where}: match row needs 5 cells`); process.exit(2); }
    expected = cells[4];
    actual = m ? "1" : "0";
  } else {
    if (!/^[0-9]+$/.test(cells[4]) || cells.length !== 5 + Number(cells[4])) {
      console.error(`${where}: group count ${cells[4]} does not match the ${cells.length - 5} groups listed`);
      process.exit(2);
    }
    expected = cells.slice(4).map((c) => unescape(c, where)).join("\t");
    actual = m ? [m.length, ...Array.from(m, (g) => g ?? "")].join("\t") : "0";
  }
  if (source === "pinned") {
    pinned++;
    if (expected !== actual) pinnedDiffer++;
    return;
  }
  checked++;
  if (expected !== actual) {
    failed++;
    console.log(`FAIL ${where} ${kind} /${cells[2]}/ on "${cells[3]}": expected ${JSON.stringify(expected)}, Node gives ${JSON.stringify(actual)}`);
  }
});

console.log(`${checked} ecma rows checked, ${failed} differ; ${pinned} pinned rows not checked, ${pinnedDiffer} of them differ from Node`);
if (checked === 0) {
  console.error(`${path}: no ecma rows`);
  process.exit(2);
}
process.exit(failed ? 1 : 0);
