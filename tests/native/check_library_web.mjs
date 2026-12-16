import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const m=await import(pathToFileURL(process.argv[2]).href);
const out=[];
m.awaken(x=>out.push(x));
assert.deepEqual(out,[3,9,8]);
console.log("PASS: typed Codex standard numeric library JS parity");
