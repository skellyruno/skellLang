import assert from "node:assert/strict";
import {pathToFileURL} from "node:url";
import path from "node:path";
const root=process.argv[2];
const m=await import(pathToFileURL(path.join(root,"app.mjs")).href);
const result=[];
m.awaken(v=>result.push(v));
assert.deepEqual(result,[2,-2,4]);
console.log("PASS: packaged Codex web app and expanded standard library");
