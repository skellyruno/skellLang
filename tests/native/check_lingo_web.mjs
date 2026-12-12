import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const p=await import(pathToFileURL(process.argv[2]).href);
const output=[];
p.awaken(v=>output.push(v));
assert.deepEqual(output,["Skellynem",8]);
console.log("PASS: same Skellenese aliases executed on web target");
