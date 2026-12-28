const test = require("node:test");
const assert = require("node:assert/strict");
const fs = require("fs");
const path = require("path");

test("screen text has no explanations in parentheses", () => {
  const text = fs.readFileSync(path.join(__dirname, "../../ui/lang.ja.js"), "utf8");
  const bad = text.split("\n").filter((line) => /^\s*"[^"]+":\s*".*[（(].*[)）]/.test(line));
  assert.deepEqual(bad, []);
});
