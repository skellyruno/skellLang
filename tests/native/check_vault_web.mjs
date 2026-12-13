import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
const p=await import(pathToFileURL(process.argv[2]).href);
const seen=[];
p.awaken(x=>seen.push(x));
assert.deepEqual(seen,[7,"RUNO",true,"VAULT SEALED",7]);
console.log("PASS: same Vault semantics in native and web targets");
