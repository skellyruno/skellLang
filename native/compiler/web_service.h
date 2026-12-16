#pragma once
#include <string>

namespace skell::web {
inline std::string client_script(){
    return R"JS("use strict";
(() => {
  const inputs = new Map();
  for (const el of document.querySelectorAll("output[data-skell-value]"))
    inputs.set(el.dataset.skellValue, el);
  const groups = new Map();
  for (const el of document.querySelectorAll("output[data-skell-remote]")) {
    const key = el.dataset.skellSource;
    if (!groups.has(key)) groups.set(key, new Map());
    const byName = groups.get(key);
    const name = el.dataset.skellRemote;
    if (!byName.has(name)) byName.set(name, {targets: []});
    byName.get(name).targets.push(el);
  }
  async function update(key, name, group) {
    const input = inputs.get(key).textContent;
    if (input === group.previous) return;
    group.previous = input;
    group.controller?.abort();
    const controller = group.controller = new AbortController();
    const timer = setTimeout(() => controller.abort(), 10000);
    let text = "Calculation unavailable";
    try {
      const response = await fetch("/api/" + name, {
        method:"POST", headers:{"Content-Type":"application/json"},
        signal:controller.signal, body:JSON.stringify([{label:key, value:Number(input)}])
      });
      if (response.ok) {
        const [row] = await response.json();
        if (row.label === key && Number.isFinite(row.value)) text = String(row.value);
      } else if (response.status === 422) text = "Calculation failed";
    } catch (_) {
      // A later request owns the output after cancellation.
    } finally {
      clearTimeout(timer);
    }
    if (group.controller !== controller) return;
    if (text === "Calculation unavailable") group.previous = undefined;
    for (const el of group.targets) el.textContent = text;
  }
  function sync(key) {
    for (const [name, group] of groups.get(key) || []) update(key, name, group);
  }
  for (const key of groups.keys()) sync(key);
  document.addEventListener("click", event => {
    const button = event.target.closest("button[data-skell-action]");
    if (button) sync(button.dataset.skellKey);
  });
})();
)JS";
}

// Generate only exact asset names. No request path is passed to the filesystem.
inline std::string server_script(const std::string& assets){
    return "const assets = new Set(["+assets+"]);\n"+R"JS(import {createServer} from "node:http";
import {readFile} from "node:fs/promises";
const load = name => readFile(new URL(name, import.meta.url));
const math = (await WebAssembly.instantiate(await load("service.wasm"))).instance.exports;
const files = new Map();
for (const name of assets) files.set("/"+name, await load(name));
const types = {html:"text/html; charset=utf-8",css:"text/css",js:"text/javascript",wasm:"application/wasm"};
const server = createServer({requestTimeout:10000,headersTimeout:5000}, async (req,res) => {
  const send = (status, body="", type="application/json") => {
    res.writeHead(status, {"Content-Type":type,"X-Content-Type-Options":"nosniff",
      "Cache-Control":"no-store","Cross-Origin-Resource-Policy":"same-origin","Connection":"close"});
    res.end(body);
  };
  try {
    const host = "127.0.0.1:"+server.address().port;
    if (req.headers.host !== host || (req.headers.origin && req.headers.origin !== "http://"+host))
      return send(403);
    const url = req.url === "/" ? "/index.html" : req.url;
    if (req.method === "GET" && files.has(url))
      return send(200,files.get(url),types[url.split(".").pop()]);
    if (req.method !== "POST" || !url.startsWith("/api/")) return send(404);
    const name = url.slice(5);
    if (!Object.hasOwn(math,name)) return send(404);
    if (req.headers["content-type"] !== "application/json") return send(415);
    const size = Number(req.headers["content-length"]);
    if (!Number.isSafeInteger(size) || size < 1 || size > 65536) return send(413);
    const chunks = [];
    let received = 0;
    for await (const chunk of req) {
      received += chunk.length;
      if (received > size) return send(413);
      chunks.push(chunk);
    }
    if (received !== size) return send(400);
    const rows = JSON.parse(new TextDecoder("utf-8",{fatal:true}).decode(Buffer.concat(chunks)));
    if (!Array.isArray(rows) || rows.length > 256) return send(400);
    const results = [];
    for (const row of rows) {
      if (!row || typeof row.label !== "string" || row.label.length > 128 ||
          !row.label.isWellFormed() || !Number.isFinite(row.value) || Object.keys(row).length !== 2)
        return send(400);
      const value = math[name](row.value);
      if (!Number.isFinite(value)) return send(422);
      results.push({label:row.label,value});
    }
    send(200,JSON.stringify(results));
  } catch (error) {
    send(error instanceof WebAssembly.RuntimeError ? 422 : 400);
  }
});
server.maxConnections = 32;
server.listen(0,"127.0.0.1",()=>console.log("http://127.0.0.1:"+server.address().port));
)JS";
}
}
