import { pathToFileURL } from "node:url";
import assert from "node:assert/strict";
const p=await import(pathToFileURL(process.argv[2]).href);
const seen=[];
p.awaken(v=>seen.push(v));
assert.deepEqual(seen,["SKELLY",-10,false,"SIGNAL RESTORED"]);
console.log("PASS: web sigil, pulse, echo, affine vessels, fracture/mend");
