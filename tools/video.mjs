// build/teaser.svg を 1 コマずつ描いて、README 用の docs/teaser.webp と、投稿用の build/teaser.mp4 にする。
// 使い方: node tools/video.mjs <mp4-muxer の mp4-muxer.mjs> <作業フォルダ> [ブラウザの exe]
import { spawn } from "node:child_process";
import { createServer } from "node:http";
import { readFileSync, writeFileSync, mkdirSync, rmSync } from "node:fs";
import { join } from "node:path";

const [, , muxer, work, exe = "C:/Program Files (x86)/Microsoft/Edge/Application/msedge.exe"] = process.argv;
const FPS = 30, WORKERS = 8, WEBP = { w: 800, h: 450, step: 2, q: .62 };
const svg = readFileSync("build/teaser.svg", "utf8");
const T = +svg.match(/animation:a\d+ ([\d.]+)s linear infinite/)[1];
const total = Math.floor(T * FPS), frames = join(work, "frames");
rmSync(frames, { recursive: true, force: true });
mkdirSync(frames, { recursive: true });
const name = i => join(frames, String(i).padStart(5, "0") + ".jpg");

const chunks = [];
const page = `<!doctype html><meta charset="utf-8"><style>html,body{margin:0;background:#000;overflow:hidden}svg{display:block;width:1280px;height:720px}</style>${svg}`;
const encoder = `<!doctype html><script type="module">
import { Muxer, ArrayBufferTarget } from "/mux.mjs";
const post = (u, b) => fetch(u, { method: "POST", body: b });
try {
  const target = new ArrayBufferTarget(), mux = new Muxer({ target, video: { codec: "avc", width: 1280, height: 720 }, fastStart: "in-memory" });
  let bad; const enc = new VideoEncoder({ output: (c, m) => mux.addVideoChunk(c, m), error: e => bad = e });
  enc.configure({ codec: "avc1.640028", width: 1280, height: 720, bitrate: 1_900_000, framerate: ${FPS}, latencyMode: "quality" });
  const small = new OffscreenCanvas(${WEBP.w}, ${WEBP.h}), g = small.getContext("2d", { willReadFrequently: true }); g.imageSmoothingQuality = "high";
  let last, hold = 0, out = 0;
  for (let i = 0; i < ${total}; i++) {
    const bmp = await createImageBitmap(await (await fetch("/f/" + i)).blob());
    const f = new VideoFrame(bmp, { timestamp: i * 1e6 / ${FPS}, duration: 1e6 / ${FPS} });
    enc.encode(f, { keyFrame: i % 150 === 0 }); f.close();
    while (enc.encodeQueueSize > 8) await new Promise(r => setTimeout(r, 4));
    if (i % ${WEBP.step} === 0) {
      g.drawImage(bmp, 0, 0, ${WEBP.w}, ${WEBP.h}); const d = g.getImageData(0, 0, ${WEBP.w}, ${WEBP.h}).data;
      // 前のコマから変わった範囲だけを書く
      let x0 = 1e9, y0 = 1e9, x1 = -1, y1 = -1;
      if (last) { for (let y = 0; y < ${WEBP.h}; y++) for (let x = 0; x < ${WEBP.w}; x++) { const p = (y * ${WEBP.w} + x) * 4; if (Math.abs(d[p] - last[p]) + Math.abs(d[p + 1] - last[p + 1]) + Math.abs(d[p + 2] - last[p + 2]) > 26) { if (x < x0) x0 = x; if (x > x1) x1 = x; if (y < y0) y0 = y; if (y > y1) y1 = y; } } }
      else { x0 = y0 = 0; x1 = ${WEBP.w} - 1; y1 = ${WEBP.h} - 1; }
      if (x1 < 0) { bmp.close(); continue; }
      x0 &= ~1; y0 &= ~1; const c = new OffscreenCanvas(x1 - x0 + 1, y1 - y0 + 1); c.getContext("2d").drawImage(small, -x0, -y0); last = d;
      await post("/w/" + i + "/" + x0 + "/" + y0 + "/" + c.width + "/" + c.height, await c.convertToBlob({ type: "image/webp", quality: ${WEBP.q} }));
    }
    bmp.close(); if (bad) throw bad;
  }
  await enc.flush(); mux.finalize(); await post("/mp4", target.buffer); await post("/done", "ok");
} catch (e) { await post("/done", "NG " + (e.stack || e)); }
</script>`;
let finish; const done = new Promise(r => finish = r);
const server = createServer((q, r) => {
  const u = q.url;
  if (q.method === "POST") { const b = []; q.on("data", d => b.push(d)).on("end", () => { const d = Buffer.concat(b); if (u === "/mp4") writeFileSync("build/teaser.mp4", d); else if (u === "/done") finish(d.toString()); else chunks.push([...u.split("/").slice(2).map(Number), d]); r.end(); }); return; }
  const [type, body] = u === "/" ? ["text/html", page] : u === "/enc" ? ["text/html", encoder] : u === "/mux.mjs" ? ["text/javascript", readFileSync(muxer)] : u.startsWith("/f/") ? ["image/jpeg", readFileSync(name(+u.slice(3)))] : ["text/plain", ""];
  r.setHeader("content-type", type); r.end(body);
}).listen(0, "127.0.0.1");
await new Promise(r => server.on("listening", r));
const home = `http://127.0.0.1:${server.address().port}`;

const open = async (k, url) => {
  const port = 9400 + k, p = spawn(exe, ["--headless=new", `--remote-debugging-port=${port}`, `--user-data-dir=${join(work, "v" + k)}`, "--window-size=1280,720", "--hide-scrollbars", "--force-device-scale-factor=1", "about:blank"], { stdio: "ignore" });
  let tab; for (let i = 0; i < 80 && !tab; i++) { try { tab = (await (await fetch(`http://127.0.0.1:${port}/json`)).json()).find(t => t.type === "page"); } catch { } if (!tab) await new Promise(r => setTimeout(r, 200)); }
  const ws = new WebSocket(tab.webSocketDebuggerUrl), wait = {}; let id = 0;
  await new Promise(r => ws.onopen = r);
  ws.onmessage = m => { const d = JSON.parse(m.data); wait[d.id]?.(d.result ?? d); };
  const send = (method, params = {}) => new Promise(r => { wait[++id] = r; ws.send(JSON.stringify({ id, method, params })); });
  await send("Emulation.setDeviceMetricsOverride", { width: 1280, height: 720, deviceScaleFactor: 1, mobile: false });
  await send("Page.navigate", { url: home + url });
  await new Promise(r => setTimeout(r, 1500));
  return { send, close: async () => { await Promise.race([send("Browser.close"), new Promise(r => setTimeout(r, 1500))]); p.kill(); } };
};

const t0 = Date.now(); let next = 0;
await Promise.all(Array.from({ length: WORKERS }, async (_, k) => {
  const b = await open(k, "/");
  await b.send("Runtime.evaluate", { expression: "window.A=document.getAnimations();A.forEach(a=>a.pause());1" });
  for (let i; (i = next++) < total;) {
    await b.send("Runtime.evaluate", { expression: `A.forEach(a=>a.currentTime=${i / FPS * 1000});new Promise(r=>requestAnimationFrame(()=>r(1)))`, awaitPromise: true });
    writeFileSync(name(i), Buffer.from((await b.send("Page.captureScreenshot", { format: "jpeg", quality: 94 })).data, "base64"));
  }
  await b.close();
}));
console.log(`${total} コマ ${((Date.now() - t0) / 1000).toFixed(0)} 秒`);
const e = await open(WORKERS, "/enc"), result = await done;
await e.close(); server.close();
if (result !== "ok") { console.error(result); process.exit(1); }

// アニメーション WebP を組み立てる
const u24 = v => Buffer.from([v & 255, v >> 8 & 255, v >> 16 & 255]), chunk = (id, d) => { const h = Buffer.alloc(8); h.write(id); h.writeUInt32LE(d.length, 4); return Buffer.concat([h, d, Buffer.alloc(d.length & 1)]); };
const body = [chunk("VP8X", Buffer.concat([Buffer.from([2, 0, 0, 0]), u24(WEBP.w - 1), u24(WEBP.h - 1)])), chunk("ANIM", Buffer.alloc(6))];
chunks.forEach(([i, x, y, w, h, d], k) => {
  const end = k + 1 < chunks.length ? chunks[k + 1][0] : total, ms = Math.round(end * 1000 / FPS) - Math.round(i * 1000 / FPS);
  let at = 12, data = Buffer.alloc(0);
  while (at + 8 <= d.length) { const id = d.toString("latin1", at, at + 4), len = d.readUInt32LE(at + 4), full = 8 + len + (len & 1); if (id === "VP8 " || id === "VP8L" || id === "ALPH") data = Buffer.concat([data, d.subarray(at, at + full)]); at += full; }
  body.push(chunk("ANMF", Buffer.concat([u24(x / 2), u24(y / 2), u24(w - 1), u24(h - 1), u24(ms), Buffer.from([2]), data])));
});
const riff = Buffer.concat([Buffer.from("WEBP"), ...body]), head = Buffer.alloc(8); head.write("RIFF"); head.writeUInt32LE(riff.length, 4);
writeFileSync("docs/teaser.webp", Buffer.concat([head, riff]));
console.log("完了", ((Date.now() - t0) / 1000).toFixed(0) + " 秒");
