import { pathToFileURL } from "node:url";
import assert from "node:assert/strict";
const program = await import(pathToFileURL(process.argv[2]).href);
const seen=[];
program.awaken(value => seen.push(value));
assert.deepEqual(seen, ["SKELLY LIVES",55,"🩻"]);
console.log("PASS: same Codex program executes in JavaScript");
