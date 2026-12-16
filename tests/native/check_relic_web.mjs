import { pathToFileURL } from "node:url";
import assert from "node:assert/strict";
const p=await import(pathToFileURL(process.argv[2]).href);
const seen=[];
p.awaken(v=>seen.push(v));
assert.deepEqual(seen,[75]);
console.log("PASS: pinned Crypt linked and executed in JavaScript");
