// docs/teaser.svg（README 用の動く版）と build/story.html（4 コマ静止画の元）を作る。
// 使い方: node tools/teaser.mjs <opentype.js の場所> <フォントのフォルダ>
// 文字はすべて図形にするので、見る人の環境のフォントに左右されない。
import { createRequire } from "node:module";
import { mkdirSync, writeFileSync } from "node:fs";
import { join, resolve } from "node:path";
const [, , otPath, fontDir] = process.argv;
if (!fontDir) throw new Error("使い方: node tools/teaser.mjs <opentype.js の場所> <フォントのフォルダ>");
const opentype = createRequire(import.meta.url)(resolve(otPath));
const load = f => opentype.loadSync(join(fontDir, f));
const F = { d: load("DelaGothicOne-Regular.ttf"), k: load("ZenKakuGothicNew-Black.ttf"), b: load("ZenKakuGothicNew-Bold.ttf"), y: load("YujiSyuku-Regular.ttf") };

const INTRO = 3.4; // 送り手の場面の長さ
const NIGHT = 4.6;  // 徹夜の場面の長さ。これより後の場面は、その分だけ後ろへずらす
const ASK = 5.4;    // 「たとえば」の長さ
const ARUARU = 9.4 + ASK; // あるあるの長さ
const OFF = 7.2;    // 「なんか違う」の場面を延ばした分
const DARK = .7, RAGE = .4; // 暗転と絶叫を縮めた分
const PAY = .7, LAST = 1.1; // 直ったあとと、締めを延ばした分
const DEMO = 8.2;   // 「入れると、こうなる」の場面を延ばした分
const T = 27 + INTRO + OFF + NIGHT + ARUARU + DEMO - DARK - RAGE + PAY + LAST, W = 1280, H = 720;
let shift = 0;
const when = {}, note = (k, t) => { when[k] = t + shift; };
const RED = "#e8281c", INK = "#0d0f14", PAPER = "#f3efe6", BLUE = "#2b3fe0", LINE = "#cfc8b8";
let css = "", defs = "", n = 0;
const f1 = v => +v.toFixed(2);

// ---- 文字 ----
const glyphs = new Map();
const glyph = (font, ch) => {
  const key = font + ch;
  if (!glyphs.has(key)) {
    const g = F[font].charToGlyph(ch), id = "g" + glyphs.size, u = F[font].unitsPerEm;
    if (!g.index) throw new Error("字形がない: " + ch);
    defs += `<path id="${id}" d="${g.getPath(0, 0, 1000).toPathData(0)}"/>`;
    glyphs.set(key, { id, w: g.advanceWidth / u * 1000 });
  }
  return glyphs.get(key);
};
// a: 0 左 / .5 中央 / 1 右
const text = (s, x, y, size, fill, { font = "k", a = 0, stroke, sw = 0, ls = 0 } = {}) => {
  const gs = [...s].map(c => glyph(font, c)), k = size / 1000;
  let w = 0; const xs = gs.map(g => { const at = w; w += g.w + ls * 1000; return at; });
  const uses = gs.map((g, i) => `<use href="#${g.id}" x="${f1(xs[i])}"/>`).join("");
  const o = `transform="translate(${f1(x - (w - ls * 1000) * k * a)} ${y}) scale(${k})"`;
  return (stroke ? `<g ${o} fill="${stroke}" stroke="${stroke}" stroke-width="${f1(sw / k)}" stroke-linejoin="round">${uses}</g>` : "") + `<g ${o} fill="${fill}">${uses}</g>`;
};

// ---- 動き ----
const pc = t => f1(Math.min(100, Math.max(0, (t + shift) / T * 100))) + "%";
const OUT = "cubic-bezier(.16,1,.3,1)", IN = "cubic-bezier(.6,0,.9,.4)", BACK = "cubic-bezier(.3,1.7,.5,1)", INOUT = "cubic-bezier(.7,0,.3,1)";
// [秒, {x,y,s,r,o}, 次のコマまでの緩急]。省いた値は直前を引き継ぐ
const anim = (body, frames) => {
  const id = "a" + n++; let st = { x: 0, y: 0, s: 1, r: 0, o: 1 }, k = "";
  frames.forEach(([t, v, e], i) => {
    st = { ...st, ...v };
    const at = (i ? "" : "0%,") + pc(t) + (i === frames.length - 1 ? ",100%" : "");
    k += `${at}{transform:translate(${f1(st.x)}px,${f1(st.y)}px) rotate(${f1(st.r)}deg) scale(${f1(st.s)});opacity:${st.o}${e ? `;animation-timing-function:${e}` : ""}}`;
  });
  css += `@keyframes ${id}{${k}}.${id}{animation:${id} ${T}s linear infinite}`;
  return `<g class="${id}">${body}</g>`;
};
const cut = (from, to, body, extra = "") => {
  const id = "c" + n++, e = .02;
  const a = from + shift <= 0 ? "0%{opacity:1}" : `0%,${pc(from - e)}{opacity:0}${pc(from)}{opacity:1}`;
  const b = to + shift >= T ? "100%{opacity:1}" : `${pc(to - e)}{opacity:1}${pc(to)},100%{opacity:0}`;
  css += `@keyframes ${id}{${a}${b}}.${id}{animation:${id} ${T}s linear infinite}`;
  return `<g class="${id}" ${extra}>${body}</g>`;
};
const pop = (t, x, y, body, from = .4) => anim(body, [[t, { x, y, s: from, o: 0 }, BACK], [t + .28, { s: 1, o: 1 }]]);
const rise = (t, body, d = 24) => anim(body, [[t, { y: d, o: 0 }, OUT], [t + .5, { y: 0, o: 1 }]]);

const slam = (t, x, y, body, from, r) => anim(body, [[t, { x, y, s: from, r: r * 3, o: 0 }, IN], [t + .03, { o: 1 }, IN], [t + .13, { s: .92, r }, OUT], [t + .3, { s: 1 }]]);

// ---- 部品 ----
const rect = (x, y, w, h, fill, more = "") => `<rect x="${x}" y="${y}" width="${w}" height="${h}" fill="${fill}" ${more}/>`;
const path = (d, fill, more = "") => `<path d="${d}" fill="${fill}" ${more}/>`;
const cursorShape = path("M0 0V34L9 26L15 40L21 37L15 24L27 23Z", "#fff", 'stroke="#111" stroke-width="2.5" stroke-linejoin="round"');
// 送り手。kind: 新人 / 先輩 / 名人
const person = (x, y, kind) => {
  const eyes = kind === "先輩" ? [-4, 24] : [-14, 14];
  const face = `<circle cx="${x}" cy="${y}" r="44" fill="${{ 新人: "#ffb21a", 先輩: "#79c3ee", 名人: "#c9a2ff" }[kind]}"/>` + eyes.map(e => `<circle cx="${x + e}" cy="${y - 6}" r="5" fill="${INK}"/>`).join("");
  const mouth = kind === "先輩" ? path(`M${x - 2} ${y + 16}H${x + 22}`, "none", `stroke="${INK}" stroke-width="5" stroke-linecap="round"`) : path(`M${x - 16} ${y + 10}Q${x} ${y + 30} ${x + 16} ${y + 10}Z`, INK);
  const sign = {
    新人: `<g transform="translate(${x + 36} ${y + 26})" stroke="#fff" stroke-width="4" stroke-linejoin="round">${path("M0 -16L-17 -27V8L0 24Z", "#ffd400")}${path("M0 -16L17 -27V8L0 24Z", "#1a9b4c")}</g>`,
    先輩: path(`M${x - 58} ${y - 20}H${x - 88}M${x - 60} ${y + 2}H${x - 100}M${x - 56} ${y + 24}H${x - 82}`, "none", `stroke="${INK}" stroke-width="6" stroke-linecap="round"`),
    名人: path(`M${x - 46} ${y - 24}Q${x - 40} ${y - 66} ${x + 6} ${y - 62}Q${x + 50} ${y - 58} ${x + 42} ${y - 26}Q${x} ${y - 40} ${x - 46} ${y - 24}Z`, "#d8342b") + `<circle cx="${x + 4}" cy="${y - 64}" r="6" fill="#d8342b"/>` + path(`M${x + 56} ${y - 22}l5 13l13 5l-13 5l-5 13l-5 -13l-13 -5l13 -5Z`, "#ffd400"),
  }[kind];
  return face + mouth + sign;
};
const avatar = (x, y) => person(x, y, "名人");
const bubble = (s, w, fill = "#fff", ink = INK) => rect(0, -46, w, 72, fill, 'rx="22"') + path("M4 4L-20 26L30 24Z", fill) + text(s, 30, 3, 34, ink);
const fileCard = (s = 1) => `<g transform="scale(${s})">` + rect(0, 0, 400, 116, "#fff", 'rx="16"') + rect(20, 18, 64, 80, BLUE, 'rx="8"') + path("M62 18L84 40H62Z", "#aeb7ff") + text("A2", 52, 78, 26, "#fff", { font: "d", a: .5 }) + text("カット12", 106, 56, 32, INK) + text("共同制作データ  .aup2", 106, 90, 20, "#7a7f8c", { font: "b" }) + `</g>`;

const TITLE = [..."桜の降る街"];
const titleX = [210, 400, 590, 780, 970];

// 編集画面（1280x720）。プレビューは 520x292 を (380,56) に置く
const PV = { x: 380, y: 56, k: 520 / 1280 };
const inPreview = body => `<g clip-path="url(#pv)"><g transform="translate(${PV.x} ${PV.y}) scale(${PV.k})">${body}</g></g>`;
defs += `<clipPath id="pv"><rect x="${PV.x}" y="${PV.y}" width="520" height="292"/></clipPath>`;
defs += `<linearGradient id="gb" x2="0" y2="1"><stop stop-color="#3547ff"/><stop offset="1" stop-color="#1b27b8"/></linearGradient><linearGradient id="gr" x2="0" y2="1"><stop stop-color="#4a5cff"/><stop offset="1" stop-color="#2632c8"/></linearGradient><linearGradient id="gt" x2="0" y2="1"><stop stop-color="#2cc0b4"/><stop offset="1" stop-color="#17827c"/></linearGradient>`;
const frame = rect(0, 0, W, H, "#26272b") + rect(0, 0, W, 34, "#f1f1f1") + text("カット12.aup2", 18, 25, 18, "#333", { font: "b" }) +
  rect(PV.x, PV.y, 520, 292, "#000") + rect(24, 56, 332, 292, "#1b1c1f") + rect(924, 56, 332, 292, "#1b1c1f") +
  [0, 1, 2, 3, 4, 5].map(i => rect(944, 78 + i * 42, 110, 28, "#3b3d44") + rect(1064, 78 + i * 42, 172, 28, "#2c2e33")).join("") +
  [0, 1, 2, 3, 4].map(i => rect(44, 80 + i * 48, 292 - i * 26, 28, "#2c2e33", 'rx="3"')).join("") +
  rect(24, 372, 1232, 324, "#17181b") + [0, 1, 2, 3, 4].map(i => rect(24, 404 + i * 58, 1232, 1, "#303239") + text("Layer" + (i + 1), 40, 441 + i * 58, 18, "#9ea3ae", { font: "b" })).join("");
const clips = [[0, 130, 250, "冒頭.mp4", "gr"], [0, 384, 330, "本編.mp4", "gr"], [0, 718, 420, "ラスト.mp4", "gr"], [1, 180, 300, "すごい光", "gb"], [1, 560, 240, "逆再生", "gr"], [1, 850, 260, "桜吹雪", "gb"],
  [2, 130, 420, "タイトル", "gb"], [2, 640, 360, "がちがちの演出", "gt"], [3, 300, 380, "すごい光", "gb"], [3, 760, 300, "手ぶれ", "gt"], [4, 130, 900, "BGM.wav", "gr"]];
const clip = ([, , w, s, c]) => rect(0, 0, w, 46, `url(#${c})`, 'rx="2"') + text(s, 12, 31, 22, "#fff", { font: "b" });
const clipsStill = clips.map(c => `<g transform="translate(${c[1]} ${412 + c[0] * 58})">${clip(c)}</g>`).join("");
// ---- 作品「桜の降る街」。送り手の画面では、ここまで出来ている ----
let seed = 7;
const rnd = (a = 1, b = 0) => { seed = (seed * 16807) % 2147483647; return b + seed / 2147483647 * (a - b); };
const many = (k, f) => Array.from({ length: k }, (_, i) => f(i)).join("");
const MOON = [640, 262], SEA = 548;
const grad = (id, stops, attr = 'x2="0" y2="1"', kind = "linear") => { defs += `<${kind}Gradient id="${id}" ${attr}>` + stops.map(([o, c, a = 1]) => `<stop offset="${o}" stop-color="${c}"${a < 1 ? ` stop-opacity="${a}"` : ""}/>`).join("") + `</${kind}Gradient>`; };
const at = r => `gradientUnits="userSpaceOnUse" cx="0" cy="0" r="${r}"`;
const blur = v => `filter="url(#bl${v})"`, SCREEN = 'style="mix-blend-mode:screen"';
defs += [2, 5, 14, 34].map(v => `<filter id="bl${v}" x="-60%" y="-60%" width="220%" height="220%"><feGaussianBlur stdDeviation="${v}"/></filter>`).join("");
// 霞と天の川は雑音から作る。[色 r g b, 濃さ, 削り]
const noise2 = (id, fx, fy, oct, sd, [r, gg, b], k, c) => { defs += `<filter id="${id}" x="0" y="0" width="100%" height="100%"><feTurbulence type="fractalNoise" baseFrequency="${fx} ${fy}" numOctaves="${oct}" seed="${sd}"/><feColorMatrix values="0 0 0 0 ${r} 0 0 0 0 ${gg} 0 0 0 0 ${b} ${k} 0 0 0 ${c}"/></filter>`; };
noise2("nmilk", .0042, .013, 6, 11, [.74, .78, 1], 2.9, -1.25); noise2("nmist", .0022, .017, 4, 5, [.78, .8, .96], 2.5, -1.02);
grad("wsky", [[0, "#02040f"], [.32, "#081236"], [.62, "#172a63"], [.84, "#3d4a86"], [1, "#8a7fa8"]]);
grad("wmoon", [[0, "#fffef6"], [.7, "#fdf3d2"], [1, "#eed9a0"]], 'cx=".42" cy=".38" r=".7"', "radial");
grad("whalo", [[0, "#fff3cc", .75], [.28, "#e8d3a0", .32], [.6, "#8f9be0", .12], [1, "#4a5bb0", 0]], at(460), "radial");
grad("wwarm", [[0, "#ffe6a8", .95], [.25, "#ffb65c", .55], [1, "#ff8a3c", 0]], at(50), "radial");
grad("wsea", [[0, "#4f5688"], [.2, "#1f2c63"], [.6, "#0b1336"], [1, "#03050f"]]);
grad("wpet", [[0, "#ff9fc2"], [.42, "#ffd3e3"], [1, "#fff8fb"]], 'x1="0" y1="1" x2="0" y2="0"');
grad("wpetb", [[0, "#a85d8c"], [1, "#d9a5c6"]], 'x1="0" y1="1" x2="0" y2="0"');
grad("wm1", [[0, "#33427f"], [1, "#6f73a6"]]); grad("wm2", [[0, "#1b2657"], [1, "#444f88"]]);
grad("wtt", [[0, "#fffdf4"], [.6, "#fdf0cf"], [1, "#e9c987"]]);
grad("wband", [[0, "#fff", 0], [.5, "#fff"], [1, "#fff", 0]]); grad("wmistm", [[0, "#fff", 0], [.55, "#fff"], [1, "#fff", 0]]);
grad("wvig", [[.5, "#01020a", 0], [1, "#01020a", .82]], 'cx=".5" cy=".42" r=".78"', "radial");
grad("wglass", [[0, "#ffe9b0"], [1, "#ff9d3f"]]);
const petalD = "M0 0C-11 -7 -9 -21 -2 -20L0 -16L2 -20C9 -21 11 -7 0 0Z";
const flower = (id, fill, heart) => { defs += `<g id="${id}">${[0, 72, 144, 216, 288].map(r => `<path d="${petalD}" transform="rotate(${r})" fill="url(#${fill})"/>`).join("")}<circle r="2.6" fill="${heart}"/></g>`; };
flower("wfl", "wpet", "#f0b65a"); flower("wfb", "wpetb", "#8a4a72");
// 空: 天の川と星
defs += `<mask id="mband" maskUnits="userSpaceOnUse" x="-1300" y="-150" width="2600" height="300"><rect x="-1300" y="-150" width="2600" height="300" fill="url(#wband)"/></mask><mask id="mmist" maskUnits="userSpaceOnUse" x="-200" y="0" width="1700" height="230"><rect x="-200" y="0" width="1700" height="230" fill="url(#wmistm)"/></mask>`;
const star = (r0, r1, o) => `<circle cx="${f1(rnd(1330, -50))}" cy="${f1(rnd(500, -30) * rnd(1, .4))}" r="${f1(rnd(r1, r0))}" fill="${["#fff", "#dfe6ff", "#fff1d6"][Math.floor(rnd(3))]}" opacity="${f1(rnd(o, .25))}"/>`;
defs += `<g id="wskyg">${rect(-60, -60, 1400, SEA + 62, "url(#wsky)")}<g transform="translate(560 190) rotate(-27)" ${SCREEN}><g mask="url(#mband)"><rect x="-1300" y="-150" width="2600" height="300" filter="url(#nmilk)"/></g></g>${many(330, () => star(.35, 1.15, .8))}</g>` +
  [0, 1, 2].map(k => `<g id="wst${k}">${many(20, () => star(1.1, 2, 1))}${many(3, () => { const x = rnd(1240, 40), y = rnd(260, 20), l = rnd(17, 9); return path(`M${f1(x)} ${f1(y - l)}L${f1(x + 1)} ${f1(y - 1)}L${f1(x + l)} ${f1(y)}L${f1(x + 1)} ${f1(y + 1)}L${f1(x)} ${f1(y + l)}L${f1(x - 1)} ${f1(y + 1)}L${f1(x - l)} ${f1(y)}L${f1(x - 1)} ${f1(y - 1)}Z`, "#f4f6ff"); })}</g>`).join("");
defs += `<g id="wmo"><circle r="460" fill="url(#whalo)" ${SCREEN}/><circle r="176" fill="#fff0c2" opacity=".4" ${blur(34)}/><circle r="152" fill="url(#wmoon)"/><g fill="#cdb98a" opacity=".3" ${blur(14)}><ellipse cx="-46" cy="-34" rx="52" ry="38"/><ellipse cx="36" cy="22" rx="60" ry="32"/><ellipse cx="-24" cy="70" rx="38" ry="22"/><ellipse cx="62" cy="-58" rx="26" ry="20"/></g></g>`;
defs += `<g id="wmist" mask="url(#mmist)"><rect x="-200" y="0" width="1700" height="230" filter="url(#nmist)"/></g>`;
// 山
const ridge = (y, a, k, s) => "M-60 " + (SEA + 4) + many(29, i => `L${-60 + i * 50} ${f1(y - Math.abs(Math.sin(i * k + s)) * a - Math.sin(i * k * 2.7 + s) * a * .22)}`) + `V${SEA + 4}Z`;
// 町: 瓦屋根、格子窓、五重塔、提灯
let flat = "", town = "", backTown = "";
const lamps = [];
const roof = (x, y, w, h, o) => `M${f1(x - o)} ${f1(y + 3)}Q${f1(x + w * .08)} ${f1(y - h * .18)} ${f1(x + w * .22)} ${f1(y - h)}H${f1(x + w * .78)}Q${f1(x + w * .92)} ${f1(y - h * .18)} ${f1(x + w + o)} ${f1(y + 3)}Z`;
const house = (x, w, h, rh, near) => {
  const y = SEA - h, shape = `M${f1(x)} ${SEA}V${f1(y)}H${f1(x + w)}V${SEA}Z` + roof(x, y, w, rh, 9); flat += shape;
  let s = path(shape, near ? "#0a0f2a" : "#151d47") + path(`M${f1(x + w * .2)} ${f1(y - rh)}H${f1(x + w * .8)}`, "none", `stroke="${near ? "#6e7cc0" : "#4b5796"}" stroke-width="2.2" stroke-linecap="round"`) + path(`M${f1(x - 9)} ${f1(y + 3)}H${f1(x + w + 9)}`, "none", `stroke="${near ? "#39457f" : "#2c3769"}" stroke-width="1.6"`);
  for (let c = x + 8; c < x + w - 16; c += 23) for (let r = y + 11; r < SEA - 13; r += 25) if (rnd() > (near ? .3 : .5)) s += rect(f1(c), f1(r), 15, 14, "url(#wglass)", `opacity="${f1(rnd(1, .55))}"`) + path(`M${f1(c + 5)} ${f1(r)}v14M${f1(c + 10)} ${f1(r)}v14M${f1(c)} ${f1(r + 7)}h15`, "none", 'stroke="#4a2410" stroke-width=".9"');
  return s;
};
for (let x = -50; x < 1330;) { const w = rnd(104, 62); backTown += house(x, w, rnd(74, 44) + (Math.abs(x - 640) > 330 ? 20 : 0), rnd(26, 18), false); x += w + rnd(8, 2); }
for (let x = -70; x < 1340;) { const w = rnd(130, 80), mid = Math.abs(x + w / 2 - 640) < 150; if (!mid) { town += house(x, w, rnd(50, 30), rnd(26, 19), true); lamps.push([x + w * .5, SEA - 8]); } x += w + rnd(26, 8); }
const pagoda = (px, k) => { let y = SEA - 30, s = ""; for (let i = 0; i < 5; i++) { const w = (96 - i * 11) * k, h = 25 * k; s += path(`M${f1(px - w * .34)} ${f1(y)}V${f1(y - h)}H${f1(px + w * .34)}V${f1(y)}Z`, "#0c1231") + many(3, j => rect(f1(px - w * .24 + j * w * .18), f1(y - h * .72), f1(w * .12), f1(h * .5), "url(#wglass)")) + path(roof(px - w / 2, y - h, w, 15 * k, 13 * k), "#0a0f2a") + path(`M${f1(px - w / 2 - 13 * k)} ${f1(y - h + 3)}Q${f1(px)} ${f1(y - h - 4)} ${f1(px + w / 2 + 13 * k)} ${f1(y - h + 3)}`, "none", 'stroke="#7f8dd0" stroke-width="1.7"'); flat += `M${f1(px - w * .34)} ${f1(y)}V${f1(y - h)}H${f1(px + w * .34)}V${f1(y)}Z` + roof(px - w / 2, y - h, w, 15 * k, 13 * k); y -= h + 13 * k; } const tip = `M${px - 1.6} ${f1(y)}V${f1(y - 48 * k)}H${px + 1.6}V${f1(y)}Z`; flat += tip; return s + path(tip, "#5a68ab"); };
const tower = pagoda(1008, 1.16);
// 太鼓橋
const bridge = path(`M452 ${SEA + 8}Q640 ${SEA - 74} 828 ${SEA + 8}L812 ${SEA + 8}Q640 ${SEA - 46} 468 ${SEA + 8}Z`, "#5c1626") + path(`M452 ${SEA - 12}Q640 ${SEA - 96} 828 ${SEA - 12}`, "none", 'stroke="#c23a45" stroke-width="5" stroke-linecap="round"') + many(13, i => { const u = i / 12, x = 452 + 376 * u, dy = 4 * u * (1 - u); return path(`M${f1(x)} ${f1(SEA - 14 - dy * 42)}V${f1(SEA + 6 - dy * 40)}`, "none", `stroke="${i % 4 ? "#a82f3c" : "#e8c069"}" stroke-width="${i % 4 ? 2.6 : 5}"`); });
[452, 546, 734, 828].forEach((x, i) => lamps.push([x, SEA - (i % 3 ? 62 : 22)]));
const lamp = ([x, y]) => `<g transform="translate(${f1(x)} ${f1(y)})"><circle r="50" fill="url(#wwarm)" ${SCREEN}/><ellipse rx="4.6" ry="6.4" fill="#fff0bd"/></g>`;
defs += `<g id="wtown">${backTown + tower + town + bridge + lamps.map(lamp).join("")}</g>`;
defs += `<g id="wseag">${rect(-60, SEA, 1400, 240, "url(#wsea)")}<g transform="translate(0 ${SEA * 2}) scale(1 -1)" opacity=".55" ${blur(2)}><use href="#wtown"/></g>${lamps.map(([x]) => `<ellipse cx="${f1(x)}" cy="${SEA + 46}" rx="4.5" ry="48" fill="#ffb560" opacity=".4" ${blur(5)}/>`).join("")}<ellipse cx="640" cy="${SEA + 80}" rx="118" ry="130" fill="#f7e2ae" opacity=".36" ${blur(34)}/></g>`;
const glint = k => many(k, i => { const y = SEA + 5 + Math.pow(i / k, 1.3) * 165, w = 20 + (y - SEA) * rnd(1.2, .25); return rect(f1(rnd(22, -22) - w / 2 + rnd(20, -20) * (y - SEA) / 50), f1(y), f1(w), f1(1.1 + (y - SEA) / 70), "#fff3cf", `rx="1.5" opacity="${f1(rnd(.9, .3))}"`); });
defs += `<g id="wgA">${glint(38)}</g><g id="wgB">${glint(34)}</g>`;
// 流れる灯籠
defs += `<g id="wtoro"><ellipse cy="26" rx="15" ry="34" fill="#ffae55" opacity=".5" ${blur(5)}/><circle r="50" fill="url(#wwarm)" transform="scale(1.35)" ${SCREEN}/><path d="M-11 -15H11L13 10H-13Z" fill="url(#wglass)"/><path d="M-11 -15H11M-13 10H13M0 -15V10M-12 -3H12" stroke="#5a2a12" stroke-width="1.5"/><rect x="-17" y="10" width="34" height="4" rx="2" fill="#26150f"/></g>`;
// しだれ桜。枝先ほど細く、揺れる単位ごとに分ける
const strand = (x, len, bend, fl, k0, k1) => { let s = path(`M${f1(x)} -30Q${f1(x + bend * .25)} ${f1(len * .45)} ${f1(x + bend)} ${f1(len)}`, "none", 'stroke="#2a1a36" stroke-width="1.7" stroke-linecap="round"'); const c = Math.round(len / 8.5); for (let i = 1; i <= c; i++) { const u = i / c, px = (1 - u) ** 2 * x + 2 * u * (1 - u) * (x + bend * .25) + u * u * (x + bend), py = (1 - u) ** 2 * -30 + 2 * u * (1 - u) * len * .45 + u * u * len; s += `<use href="#${fl}" transform="translate(${f1(px + rnd(10, -10) * (1.2 - u * .6))} ${f1(py + rnd(6, -6))}) rotate(${Math.round(rnd(360))}) scale(${f1(rnd(k1, k0) * (1.1 - u * .45))})"/>`; } return s; };
const curtain = (id, side, count, spread, long, fl, k0, k1) => [0, 1, 2, 3].forEach(q => { defs += `<g id="${id}${q}">` + many(count, () => { const u = Math.pow(rnd(), 1.25), x = side < 0 ? -30 + u * spread : 1310 - u * spread; return strand(x, long * (1 - u * .72) * rnd(1.08, .72), -side * rnd(26, 6), fl, k0, k1); }) + "</g>"; });
curtain("wlb", -1, 5, 430, 400, "wfb", .34, .55); curtain("wrb", 1, 5, 430, 430, "wfb", .34, .55);
curtain("wlf", -1, 5, 330, 470, "wfl", .42, .74); curtain("wrf", 1, 5, 300, 500, "wfl", .42, .74);
const many2 = (t0, t1, step, f) => { const o = []; for (let k = 0, t = t0; t <= t1; t += step, k++) o.push([t, f(k), "ease-in-out"]); return o; };
const TY = [98, 202, 304, 408, 514], TS = 112;
// slow: 水面の灯籠から月までカメラを引き、題字をゆっくり出す
const wow = (t0, t1, slow = true) => {
  const lead = slow ? 1.25 : .3, pace = slow ? .26 : .15;
  const d = t1 - t0, U = id => `<use href="#${id}"/>`, drift = (body, a, b) => anim(body, [[t0, a], [t1, b]]);
  const sway = (id, a) => [0, 1, 2, 3].map(q => anim(U(id + q), many2(t0 - q * .35, t1 + 1.6, 1.6, k => ({ r: (k % 2 ? a : -a) * (.7 + q * .15), x: k % 2 ? 5 : -5 })))).join("");
  const flake = (s0, s1, fall, extra = "") => { const x = rnd(1420, 0), y = rnd(600, -140), r = rnd(360), s = rnd(s1, s0), k = fall * d; return anim(`<path d="${petalD}" fill="url(#wpet)" ${extra}/>`, [[t0, { x, y, r, s }, "ease-in-out"], [t0 + d * .33, { x: x - k * .3 + 22, y: y + k * .27, r: r + 100 }, "ease-in-out"], [t0 + d * .66, { x: x - k * .45 - 18, y: y + k * .62, r: r + 150 }, "ease-in-out"], [t1, { x: x - k * .8, y: y + k, r: r + 270 }]]); };
  const char = (c, i) => { const s = t0 + lead + i * pace, y = TY[i], G = (fill, o = {}) => text(c, 640, y, TS, fill, { font: "y", a: .5, ...o });
    return anim(`<g ${blur(14)}>${G("#fff0c4", { stroke: "#ffe3a0", sw: 10 })}</g>`, [[s - .3, { o: 0 }, OUT], [s + .25, { o: 1 }, "ease-out"], [s + 1.1, { o: .5 }]]) + anim(`<g ${blur(5)}>${G("#0b1236", { stroke: "#0b1236", sw: 13 })}</g>`, [[s, { o: 0 }], [s + .6, { o: .8 }]]) + anim(`<g ${blur(5)}>${G("#fffbe8")}</g>`, [[s - .15, { o: 0, y: -10 }, OUT], [s + .2, { o: 1 }, OUT], [s + .75, { o: 0, y: 0 }]]) + anim(G("url(#wtt)", { stroke: "#141c4a", sw: 5 }), [[s + .05, { o: 0, y: -6 }, OUT], [s + .7, { o: 1, y: 0 }]]); };
  return `<g clip-path="url(#half0)">` + anim(drift(U("wskyg"), { x: 0 }, { x: -12, y: 6, s: 1.02 }) + [0, 1, 2].map(k => anim(U("wst" + k), many2(t0 - k * .3, t1 + .9, .9, j => ({ o: j % 2 ? 1 : .25 })))).join("") +
    anim(path("M0 0L-190 -62L-188 -66Z", "url(#wband)") + '<circle r="2.4" fill="#fff"/>', [[t0 + .9, { x: 300, y: 60, r: 0, o: 0 }], [t0 + 1, { o: 1 }], [t0 + 1.55, { x: 560, y: 145, o: 0 }]]) +
    `<g transform="translate(${MOON[0]} ${MOON[1]})">` + drift(U("wmo"), { y: 16 }, { y: -4 }) + "</g>" +
    path(ridge(452, 74, .43, 1.1), "url(#wm1)", 'opacity=".85"') + drift(`<g transform="translate(0 330)" opacity=".75">${U("wmist")}</g>`, { x: 0 }, { x: -70 }) + path(ridge(500, 58, .61, .3), "url(#wm2)") + drift(`<g transform="translate(0 400)" opacity=".8">${U("wmist")}</g>`, { x: -90 }, { x: 10 }) +
    drift(U("wseag") + U("wtown"), { s: 1 }, { x: -13, y: -8, s: 1.02 }) +
    `<g transform="translate(${MOON[0]} 0)">` + anim(U("wgA"), many2(t0, t1 + .7, .7, k => ({ x: k % 2 ? 7 : -7, o: k % 2 ? 1 : .3 }))) + anim(U("wgB"), many2(t0, t1 + .7, .7, k => ({ x: k % 2 ? -7 : 7, o: k % 2 ? .25 : 1 }))) + "</g>" +
    [[150, 604, .62], [330, 648, .95], [500, 592, .5], [770, 612, .66], [930, 662, 1.05], [1120, 598, .56], [1230, 640, .85], [610, 676, 1.15]].map(([x, y, s], i) => anim(`<g transform="scale(${s})">${U("wtoro")}</g>`, many2(t0, t1 + 1, 1, k => ({ x: x - k * 11 * s, y: y + (k % 2 ? 2.5 : -2.5), r: (k + i) % 2 ? 1.6 : -1.6 })))).join("") +
    drift(`<g transform="translate(0 452)" opacity=".5">${U("wmist")}</g>`, { x: 30 }, { x: -60 }) +
    `<g opacity=".8" ${blur(2)}>` + sway("wlb", .8) + sway("wrb", -.8) + "</g>" + many(26, () => flake(.32, .6, 62)) +
    TITLE.map(char).join("") + anim(`<g transform="translate(734 512)">${rect(-17, -17, 34, 34, "#b3202c", 'rx="4"') + text("雅", 0, 9.5, 27, "#fff3e2", { font: "y", a: .5 })}</g>`, [[t0 + lead + pace * 5 + .2, { o: 0 }], [t0 + lead + pace * 5 + .45, { o: 1 }]]) +
    sway("wlf", 1.3) + sway("wrf", -1.3) + many(15, () => flake(.7, 1.15, 105)) + many(7, () => flake(2, 3.4, 190, blur(2) + ' opacity=".75"')), [[t0, slow ? { x: -256, y: -288, s: 1.4 } : { x: -51, y: -40, s: 1.08 }, slow ? "cubic-bezier(.45,0,.15,1)" : OUT], [t0 + (slow ? 2.3 : 1.8), { x: 0, y: 0, s: 1 }]]) +
    rect(0, 0, W, H, "url(#wvig)") + anim(rect(0, 0, W, H, "#02040f"), [[t0, { o: 1 }, "ease-out"], [t0 + .7, { o: 0 }]]) + "</g>";
};
defs += `<clipPath id="half0"><rect width="1280" height="720"/></clipPath>`;
// 足りないまま開いた画面。空と光と桜の素材、字体、動きが無い。エラーは出ない
const offScene = rect(0, 0, W, SEA + 2, "#2b3657") + `<circle cx="${MOON[0]}" cy="${MOON[1]}" r="152" fill="#d9d6c6"/>` + path(flat, "#1a2140") + rect(0, SEA, W, H - SEA, "#222c4b") + TITLE.map((c, i) => text(c, 640, TY[i], 100, "#fff", { font: "b", a: .5, stroke: "#1a2140", sw: 8 })).join("");

// 締切までの残り。右上に出し続ける
const left = s => { const [h, m] = s.split(":").map(Number); return "あと" + (h ? h + "時間" : "") + m + "分"; };
const hud = s => rect(948, 0, 332, 56, INK) + text("締切まで", 966, 37, 20, "#fff", { font: "b" }) + text(left(s), 1262, 38, 25, "#ff5a4a", { a: 1 });
// ---- 送ってくる人たち。みんな、自分の PC では動いている ----
const people = [["新人", "新人さん", "はじめたばかり。共有も初めて", "できました！"], ["先輩", "いそがしい先輩", "送ったら、もう次の仕事へ", "あとは、よろしく！"], ["名人", "すごくうまい人", "作るのに夢中", "いいの、できた！"]];
const intro = cut(0, INTRO, rect(0, 0, W, H, "#ffe3b8") + text("プロジェクトは、いろんな人から届く。", 640, 92, 46, INK, { a: .5 }) +
  people.map(([kind, name, note, say], i) => pop(-.5, 44 + i * 404, 140, rect(0, 0, 384, 420, "#fff", 'rx="24"') +
    `<g transform="translate(192 122) scale(1.5)">${person(0, 0, kind)}</g>` + text(name, 192, 250, 38, INK, { a: .5 }) + text(note, 192, 290, 23, "#6b6a63", { font: "b", a: .5 }) +
    rect(34, 324, 316, 66, "#bcd3e6", 'rx="20"') + text(say, 192, 368, 30, INK, { a: .5 }), .7)).join("") +
  [0, 1, 2].map(i => slam(.8 + i * .14, 372 + i * 404, 176, `<circle r="42" fill="#13885a" stroke="#fff" stroke-width="6"/>` + path("M-18 0L-5 14L19 -14", "none", 'stroke="#fff" stroke-width="10" stroke-linecap="round" stroke-linejoin="round"'), 2.4, -8)).join("") +
  cut(1.2, INTRO, rise(1.2, text("みんな、自分のPCでは、ちゃんと動いてる。", 640, 648, 42, INK, { a: .5 }))));
shift = INTRO;
// ---- 1. 届く ----
const S1 = 2.7;
const chat = rect(0, 0, W, H, "#bcd3e6") + rect(0, 0, W, 76, "#a7c3da") + text("制作チャット", 60, 50, 30, "#1f3346");
const arrive = cut(0, S1, chat + hud("10:18") + avatar(200, 214) + pop(.2, 290, 216, bubble("カット12、できました！", 440)) + pop(.75, 290, 316, bubble("こっちでは完璧に動いてます！", 540)) + pop(1.25, 290, 372, fileCard(1.25)) +
  anim(cursorShape, [[1.5, { x: 1120, y: 660 }, INOUT], [2.2, { x: 640, y: 450 }], [2.3, { s: .82 }], [2.42, { s: 1 }]]));

// ---- 2. 「変更しますか？」に OK。直ったつもり ----
const S2 = 6.1;
const askBody = rect(8, 10, 660, 250, "#000", 'opacity=".35" rx="8"') + rect(0, 0, 660, 250, "#fbfbfb", 'rx="8" stroke="#7b7f88"') + text("AviUtl ExEdit2", 18, 27, 17, "#333", { font: "b" }) + rect(0, 196, 660, 54, "#ececec") +
  ["プロジェクトファイルのパスが変更されています。", "以前のプロジェクトパスの配下の指定ファイルが存在しない場合は", "現在のプロジェクトパスの配下に変更しますか？"].map((s, i) => text(s, 30, 80 + i * 36, 20, "#161616", { font: "b" })).join("") +
  rect(400, 206, 112, 34, "#fff", `rx="4" stroke="${BLUE}" stroke-width="2"`) + text("OK", 456, 230, 18, "#161616", { font: "b", a: .5 }) + rect(526, 206, 112, 34, "#fff", 'rx="4" stroke="#a5a8af"') + text("Cancel", 582, 230, 18, "#161616", { font: "b", a: .5 });
const toast = rect(-300, -62, 600, 124, "#111", 'rx="14"') + path("M-238 -2L-216 22L-176 -26", "none", 'stroke="#59e08c" stroke-width="12" stroke-linecap="round" stroke-linejoin="round"') + text("よし、直ったはず。", -140, 14, 40, "#fff");
const errors = cut(S1, S2, frame + cut(4.75, S2, inPreview(offScene) + clipsStill) + cut(S1, 4.75, pop(2.9, 310, 210, askBody, .85)) +
  anim(cursorShape, [[3.2, { x: 1120, y: 660 }, INOUT], [4.4, { x: 772, y: 436 }], [4.5, { s: .8 }], [4.62, { s: 1 }]]) + cut(S1, 4.75, hud("10:16")) + cut(4.75, S2, hud("10:15")) +
  pop(5, 640, 360, toast, .7));

// ---- 3. エラーは出ない。でも、なんか違う ----
const S3 = 9.0, OFFEND = S3 + OFF, REVEAL = 8.9, SPLIT = 13.6;
defs += `<clipPath id="half"><rect width="1280" height="720" rx="26"/></clipPath>`;
const half = (x, body) => `<g transform="translate(${x} 132) scale(.46)"><g clip-path="url(#half)">${body}</g></g>`;
note("reveal", REVEAL + 3.6);
const uneasy = cut(S2, OFFEND,
  cut(S2, REVEAL, offScene + rect(0, 676, W, 44, INK) + rect(24, 694, 1232, 8, "#3a3d46", 'rx="4"') + anim(`<circle cx="0" cy="698" r="11" fill="#fff"/>`, [[S2, { x: 60 }], [REVEAL, { x: 520 }]]) + hud("10:12") +
    pop(7.0, 880, 470, rect(-120, -46, 240, 78, INK, 'rx="39"') + text("……ん？", 0, 10, 42, "#fff", { a: .5 }), .7)) +
  cut(7.95, REVEAL, rect(0, 566, W, 110, INK) + rise(7.95, text("なんか、違う。", 640, 648, 72, "#fff", { font: "d", a: .5 }), 14)) +
  cut(REVEAL, SPLIT, wow(REVEAL, SPLIT) + rise(REVEAL + 2.8, rect(0, 636, W, 84, INK, 'opacity=".7"') + text("あの人の画面では、こうだった。", 640, 692, 40, "#fff", { a: .5 }))) +
  cut(SPLIT, OFFEND, rect(0, 0, W, H, INK) + text("あの人の画面", 36, 98, 34, "#fff") + text("こっちの画面", 656, 98, 34, "#fff") +
    half(36, wow(SPLIT - 3.6, OFFEND)) + half(656, offScene) +
    rise(SPLIT + .4, text("エラーは、出ない。", 640, 568, 70, "#ffd400", { font: "d", a: .5 })) + rise(SPLIT + 1.1, text("だから、どこが違うのか分からない。", 640, 646, 40, "#fff", { a: .5 }))));

shift = INTRO + OFF;
// ---- 夜が溶ける ----
const clock = [["23:58", 0], ["0:41", .7], ["1:36", 1.3], ["2:52", 1.85], ["4:10", 2.35], ["5:37", 2.85], ["7:05", 3.35], ["8:21", 3.85], ["9:02", 4.35]].map(([s, t]) => [s, t * .8]);
const skies = ["#0b1026", "#0b1026", "#0a0e20", "#0d1230", "#1a1f4a", "#54406e", "#d9805f", "#f0b878", "#a9d3ea"];
const chores = [["フォントを入れた", "まだ、なんか違う", .5], ["動きを直した", "まだ、なんか違う", 1.4], ["素材を送ってもらった", "聞いてよかった。でも、なんか違う", 2.3], ["過去ログを掘り返した", "それっぽいのを入れた。なんか違う", 3.2]].map(([a, b, t]) => [a, b, t * .8]);
// 夜が更けるほど、追い詰められていく飲み物。下端が原点
const bolt = (c, k = 1) => path("M3 -46L-9 -26H-1L-4 -10L9 -31H1Z", c, `transform="scale(${k})"`);
const mug = rect(-20, -42, 38, 42, "#f6f1e6", 'rx="6"') + path("M18 -34h8q10 0 10 11t-10 11h-8", "none", 'stroke="#f6f1e6" stroke-width="6"') + rect(-15, -36, 28, 7, "#5a3622", 'rx="2"');
const can = (c, c2, art, h = 58) => rect(-15, -h, 30, h, c, 'rx="5"') + rect(-13, -h - 3, 26, 5, "#cfd5de", 'rx="2"') + rect(-13, -4, 26, 4, "#cfd5de", 'rx="2"') + rect(-15, -h + 6, 5, h - 12, "#fff", 'opacity=".25"') + rect(-15, -12, 30, 4, c2) + art;
const tea = path("M-6 -66H6V-58Q15 -54 15 -44V-4Q15 0 11 0H-11Q-15 0 -15 -4V-44Q-15 -54 -6 -58Z", "#8fc46a") + rect(-7, -71, 14, 8, "#fff", 'rx="2"') + rect(-15, -40, 30, 24, "#f4f8e8") + path("M-7 -24Q-8 -36 7 -36Q7 -24 -7 -24Z", "#3f8a3c");
const tonic = path("M-5 -46H5V-38Q12 -35 12 -28V-3Q12 0 9 0H-9Q-12 0 -12 -3V-28Q-12 -35 -5 -38Z", "#7a3d12") + rect(-7, -51, 14, 7, "#e6c15a", 'rx="2"') + rect(-12, -26, 24, 18, "#ffd23c") + path("M0 -24V-10M-7 -17H7", "none", `stroke="${RED}" stroke-width="4"`);
const water = path("M-16 -48H16L12 0H-12Z", "#eaf6ff", 'opacity=".55"') + path("M-14.5 -32H14.5L12 0H-12Z", "#7cc4f0") + path("M-16 -48H16L12 0H-12Z", "none", 'stroke="#fff" stroke-width="2.5"');
const drinks = [mug, tea, mug, can("#2f7de0", "#ffd400", bolt("#ffd400")), can("#8a5a33", "#f3dfb8", `<ellipse cy="-26" rx="7" ry="10" fill="#f3dfb8"/>` + path("M2 -35Q-5 -26 2 -17", "none", 'stroke="#8a5a33" stroke-width="2.5"'), 46), can("#3a3f4d", "#59e08c", bolt("#59e08c", 1.15), 68), tonic, can("#c9202a", "#fff", bolt("#fff", 1.15), 68), water];
const nightEnd = S3 + NIGHT;
const night = cut(S3, nightEnd, clock.map(([s, t], i) => {
  const to = i < clock.length - 1 ? S3 + clock[i + 1][1] : nightEnd;
  return cut(S3 + t, to, rect(0, 0, W, H, skies[i]) + anim(text(s, 72, 330, 210, i > 5 ? INK : "#fff", { font: "d" }), [[S3 + t, { y: -26 }, OUT], [S3 + t + .22, { y: 0 }]]));
}).join("") +
  cut(S3, S3 + 2.68, text("直す。見る。なんか違う。", 80, 120, 40, "#fff")) + cut(S3 + 2.68, nightEnd, text("直す。見る。なんか違う。", 80, 120, 40, INK)) +
  clock.map(([, t], i) => cut(S3 + t, i < 8 ? S3 + clock[i + 1][1] : nightEnd, text("修正 " + (i + 1) + " 回目", 80, 524, 46, i > 5 ? INK : "#ffd400"))).join("") +
  clock.map((_, i) => pop(S3 + clock[i][1] + .1, 102 + i * 68, 440, drinks[i], .3)).join("") +
  chores.map(([a, b, t], i) => pop(S3 + t, 760, 96 + i * 112, rect(0, 0, 460, 94, "#fff", 'rx="12"') + text(a, 24, 40, 26, INK) + text(b, 24, 74, 21, "#7a7770", { font: "b" }), .85) +
    slam(S3 + t + .5, 1172, 143 + i * 112, path("M-20 -20L20 20M20 -20L-20 20", "none", `stroke="${RED}" stroke-width="12" stroke-linecap="round"`), 3, 0)).join("") +
  rect(80, 604, 1140, 34, INK) + `<clipPath id="bar"><rect x="86" y="610" width="1128" height="22"/></clipPath><g clip-path="url(#bar)">` +
  anim(rect(86, 610, 1128, 22, RED), [[S3, { x: -40 }, "ease-in"], [S3 + 3.48, { x: -1021 }]]) + "</g>" +
  clock.map(([, t], i) => cut(S3 + t, i < 8 ? S3 + clock[i + 1][1] : nightEnd, text("締切まで " + left(["10:02", "9:19", "8:24", "7:08", "5:50", "4:23", "2:55", "1:39", "0:58"][i]), 80, 590, 26, i > 5 ? INK : "#fff"))).join(""));
shift = INTRO + OFF + NIGHT;
// ---- 4. 無音 ----
const S4 = 10.5, DARKEND = S4 - DARK;
const silence = cut(S3, DARKEND, rect(0, 0, W, H, "#000") + cut(9.1, DARKEND, text("残り", 640, 372, 44, "#fff", { a: 1 })) + cut(9.25, DARKEND, text("58分", 656, 372, 44, "#fff")));

shift = INTRO + OFF + NIGHT - DARK;
// ---- 5. 激怒 ----
const S5 = 14.3, HIT = 11.75;
const rays = (count, inner, seed) => Array.from({ length: count }, (_, i) => {
  const a = (i + ((i * seed) % 7) / 9) / count * Math.PI * 2, w = .012 + ((i * 13) % 9) / 320, r = inner + ((i * 37) % 11) * 13;
  const p = (t, q, e = 1) => `${Math.round(640 + Math.cos(t) * q * 1.45)} ${Math.round(360 + Math.sin(t) * q * e)}`;
  return `M${p(a, r)}L${p(a - w, 1000)}L${p(a + w, 1000)}Z`;
}).join("");
defs += `<pattern id="dot" width="18" height="18" patternUnits="userSpaceOnUse" patternTransform="rotate(30)"><circle cx="9" cy="9" r="4.6" fill="#a30f0a"/></pattern>`;
css += `@keyframes q1{0%{transform:translate(0,0)}20%{transform:translate(9px,-7px) rotate(.4deg)}40%{transform:translate(-8px,6px) rotate(-.5deg)}60%{transform:translate(6px,8px)}80%{transform:translate(-9px,-5px) rotate(.3deg)}100%{transform:translate(0,0)}}.q1{animation:q1 .19s linear infinite;transform-origin:640px 360px}`;
// カギ括弧 8 重。内から外へ積む
const bracket = (i, close) => {
  const d = i * 19, x = 172 - d, y = 158 - d * .98, L = 210 + d * 1.5, V = 150 + d * 1.1, w = 9 + i * .9;
  const b = path(`M${f1(x)} ${f1(y)}H${f1(x + L)}V${f1(y + w)}H${f1(x + w)}V${f1(y + V)}H${f1(x)}Z`, "#fff");
  return close ? `<g transform="rotate(180 640 360)">${b}</g>` : b;
};
const MASH = ["くぇrちゅい", "kjhgfg", "shrg"];
const mash = MASH.flatMap((row, r) => [...row].map((c, i) => ({ c, r, i, n: row.length })));
const mashAt = ({ r, i, n: len }, k) => ({ x: 640 + (i - (len - 1) / 2) * [182, 168, 186][r] + ((k * 37) % 23) - 11, y: [236, 410, 578][r] + ((k * 53) % 37) - 18, a: ((k * 47) % 35) - 17, z: 170 + ((k * 29) % 5) * 15 });
const mashChar = (m, k, z) => text(m.c, 0, 0, z, k % 3 ? "#fff" : "#ffd400", { font: "d", a: .5, stroke: INK, sw: 32 });
const mashIn = mash.map((m, k) => { const p = mashAt(m, k); return slam(10.95 + k * .1 - k * k * .0018, p.x, p.y, mashChar(m, k, p.z), 3.4, p.a); }).join("");
note("rage", 13.4);
const mashStill = mash.map((m, k) => { const p = mashAt(m, k); return `<g transform="translate(${p.x} ${p.y}) rotate(${p.a})">${mashChar(m, k, p.z)}</g>`; }).join("");
const crack = path("M640 360L700 250L676 190L780 60L770 0M640 360L540 300L470 330L330 220L180 240L0 130M640 360L760 420L800 520L930 560L1010 720M640 360L590 470L610 560L520 720M700 250L860 230L980 120L1280 90M760 420L960 400L1280 470M540 300L500 180L380 0M590 470L420 500L240 640L160 720", "none", `stroke="${INK}" stroke-width="7" stroke-linejoin="bevel"`);
const rageBack = rect(-40, -40, 1360, 800, RED) + rect(-40, -40, 1360, 800, "url(#dot)") + path(rays(72, 330, 5), INK);
const rageAll = rageBack;
const rage = cut(S4, S5 - RAGE, rageBack + `<g class="q1">` + cut(HIT + .55, S5, crack) +
  Array.from({ length: 8 }, (_, i) => slam(10.5 + i * .06, 0, 0, bracket(i), 1.15, 0)).join("") +
  Array.from({ length: 8 }, (_, i) => slam(12.65 + i * .05, 0, 0, bracket(i, true), 1.15, 0)).join("") + mashIn + `</g>` +
  pop(12.5, 640, 686, rect(-256, -40, 512, 68, INK, 'rx="34"') + text("（言葉にならない感情）", 0, 8, 38, "#fff", { a: .5 }), .6));
const rageStill = rageAll + crack + [0, 1, 2, 3, 4, 5, 6, 7].map(i => bracket(i) + bracket(i, true)).join("") +
  mashStill;

// ---- AviUtl2 共有あるある ----
shift = INTRO + OFF + NIGHT - DARK - RAGE;
const P = S5, pEnd = S5 + ARUARU, STEP = 2.4;
const say = (t, a, b, ink = INK) => {
  const size = 80, w = [...a].map(c => glyph("d", c).w * size / 1000);  // 字送りは書体どおりに
  let x = 640 - w.reduce((p, q) => p + q, 0) / 2;
  return [...a].map((c, i) => { const at = x + w[i] / 2; x += w[i]; return slam(t + .04 + i * .02, at, 226, text(c, 0, 0, size, ink, { font: "d", a: .5 }), 1.5, 0); }).join("") + rise(t + .4, (b ? text(b, 640, 656, 38, ink, { a: .5 }) : ""), 16);
};
const folder = (c, s) => path("M0 20Q0 0 20 0H86L108 24H200Q216 24 216 40V146Q216 162 200 162H16Q0 162 0 146Z", c) + text(s, 108, 108, 30, "#fff", { a: .5 });
const assets = ["すごい光", "自作グロー", "謎ブラー", "神トランジション", "手ぶれ改", "粒子フィーバー", "すごい光2", "なんか揺れるやつ", "自作グロー_最終", "自作グロー_最終2", "虹", "超すごい光"];
const spots = [[210, 318], [560, 300], [930, 330], [320, 392], [720, 384], [1060, 410], [170, 470], [500, 474], [860, 480], [330, 548], [690, 556], [1040, 548]];
const hue = ["#e8281c", "#f08a00", "#c9a200", "#13885a", "#2b3fe0", "#8a3fd3"];
const cards = [
  ["#f7c948", t => say(t, "「OK」押したのに、迷子。", "場所が、あの人のPCのまま。") + pop(t + .3, 200, 340, folder(BLUE, "素材")) + rise(t + .4, rect(470, 384, 620, 76, "#fff", 'rx="12"') + text("C:\\Users\\あの人\\Desktop\\素材", 500, 434, 34, INK)) + slam(t + .65, 1120, 420, text("？", 0, 0, 130, RED, { font: "d", a: .5 }), 1.4, 12)],
  [INK, t => say(t, "独自アセット、フィーバー。", "ぜんぶ、入ってない。", "#fff") + assets.map((s, i) => { const w = s.length * 30 + 44; return pop(t + .25 + i * .06, spots[i][0], spots[i][1], rect(-w / 2, -32, w, 60, hue[i % 6], 'rx="30"') + text(s, 0, 9, 29, "#fff", { a: .5 }), .2); }).join("")],
  ["#ffc2d5", t => say(t, "フォントが、ない。", "きめたロゴが、ふつうの字に。") + cut(t, t + 1, text("桜の降る街", 640, 470, 170, "#1c2452", { font: "y", a: .5 })) + cut(t + 1, pEnd, text("桜の降る街", 640, 462, 130, "#1c2452", { font: "b", a: .5 }))],
];
// 聞いてみた結果。左が質問、右が返事
const someone = (x, y, color) => `<circle cx="${x}" cy="${y}" r="44" fill="${color}"/>` + [-14, 14].map(e => `<circle cx="${x + e}" cy="${y - 6}" r="5" fill="${INK}"/>`).join("") + path(`M${x - 14} ${y + 14}Q${x} ${y + 24} ${x + 14} ${y + 14}`, "none", `stroke="${INK}" stroke-width="5" stroke-linecap="round"`);
const asks = [["フォント、何使いました？", "新人さん", person(0, 0, "新人"), ["調べてみたんですが、", "配布が終わってて…"]], ["あの光るやつ、どこのですか？", "うまい人", person(0, 0, "名人", true), ["前から入ってました。", "たぶんこれだと思うんですが…"]], ["起きてますか？", "昔の友だち", someone(0, 0, "#ff9d8a"), ""]];
const slide = (t, x, y, body) => anim(body, [[t, { x: x - 16, y, o: 0 }, OUT], [t + .3, { x, o: 1 }]]);
const example = t => rect(0, 0, W, H, "#bcd3e6") + rise(t, text("たとえば、", 640, 150, 80, INK, { font: "d", a: .5 })) + rise(t + .2, text("ぜんぶ、別の人の話", 640, 212, 32, "#34536e", { a: .5 })) + asks.map(([q, who, face, a], i) => {
  const y = 276 + i * 124, at = t + .3 + [0, 1, 2.9][i];
  return slide(at, 48, y, rect(0, 0, 500, 86, BLUE, 'rx="26"') + text(q, 28, 55, 32, "#fff")) +
    slide(at + .35, 580, y, `<g transform="translate(40 45) scale(.8)">${face}</g>` + text(who, 108, 53, 24, "#34536e") + (a ? rect(230, 0, 422, 86, "#fff", 'rx="26"') + a.map((s, i) => text(s, 254, 38 + i * 34, 26, INK)).join("") : text("（寝てる）", 236, 55, 34, "#50687e")));
}).join("");
const starts = cards.map((_, i) => P + i * STEP);
const last = P + STEP * cards.length, ex = pEnd - ASK;
starts.push(last);
note("card", P + STEP + 1.6);
const aruaru = cut(P, pEnd, cards.map(([bg, draw], i) => { const t = starts[i]; return cut(t, starts[i + 1], rect(0, 0, W, H, bg) + draw(t)); }).join("") +
  cut(P, last, rect(0, 0, W, 84, INK) + text("AviUtl2 共有あるある", 48, 56, 36, "#fff")) + cards.map((_, i) => cut(starts[i], starts[i + 1], text(`${i + 1} / ${cards.length}`, 1232, 57, 38, "#ffd400", { font: "d", a: 1 }))).join("") +
  cut(ex, pEnd, example(ex)) + cut(last, ex, rect(0, 0, W, H, PAPER) + rise(last + .1, text("ちゃんと引き継げば、防げる。", 640, 330, 58, "#6b6a63", { a: .5 })) + rise(last + .8, text("でも、毎回は無理。", 640, 440, 92, INK, { font: "d", a: .5 }))));
shift = INTRO + OFF + NIGHT - DARK - RAGE + ARUARU;

// ---- 6. 巻き戻す ----
const S6 = 16.2;
const noise = Array.from({ length: 5 }, (_, i) => anim(rect(-20, 0, 1320, [10, 34, 6, 20, 52][i], "#fff", `opacity="${[.5, .18, .6, .3, .12][i]}"`), [[S5, { y: 760 + i * 90 }], [S5 + .95, { y: -80 - i * 40 }], [S5 + .96, { y: 780 + i * 60 }], [S6, { y: -90 }]])).join("");
const tilt = (t, body) => anim(body, [[t, { x: 34 }], [t + .1, { x: -18 }], [t + .24, { x: 0 }]]);
const rewind = cut(S5, S6, cut(S5, 14.7, tilt(S5, rageStill)) +
  cut(14.7, 15.2, tilt(14.7, offScene)) +
  cut(15.2, 15.7, frame + inPreview(offScene) + clipsStill) + cut(15.7, S6, tilt(15.7, chat + avatar(200, 214) + `<g transform="translate(290 216)">${bubble("カット12、できました！", 440)}</g><g transform="translate(290 316)">${bubble("こっちでは完璧に動いてます！", 540)}</g><g transform="translate(290 372)">${fileCard(1.25)}</g>`)) +
  rect(0, 0, W, H, "#0a1230", 'opacity=".42"') + noise + rect(36, 64, 340, 104, INK, 'rx="12"') + path("M110 84L62 116L110 148ZM166 84L118 116L166 148Z", "#fff") + text("逆再生", 190, 134, 50, "#fff") +
  [["9:02", S5], ["7:05", 14.55], ["4:10", 14.8], ["1:36", 15.05], ["23:45", 15.2], ["23:42", 15.7]].map(([s, t], i, a) => cut(t, i < 5 ? a[i + 1][1] : S6, text(s, 1210, 660, 130, "#fff", { font: "d", a: 1 }))).join(""));

// ---- 7. 入れると、こうなる ----
const S7 = 21.4, D = S6, DEND = S7 + DEMO;
const mark = (ok, x, y) => `<circle cx="${x}" cy="${y}" r="23" fill="${ok ? "#13885a" : RED}"/>` + (ok ? path(`M${x - 10} ${y}L${x - 3} ${y + 8}L${x + 11} ${y - 8}`, "none", 'stroke="#fff" stroke-width="6" stroke-linecap="round" stroke-linejoin="round"') : rect(x - 3, y - 13, 6, 16, "#fff") + rect(x - 3, y + 7, 6, 6, "#fff"));
const FIXES = [D + 4.3, D + 10.2, D + 10.8, D + 11.4, D + 12];
const needs = [["素材 4 件", "場所が変わっている"], ["画像「桜吹雪.png」", "レイヤー 2 / 0:20"], ["フォント「夜桜楷書」", "レイヤー 3 / 0:02"], ["動き「ふわふわ」", "レイヤー 3 / 0:02"], ["エフェクト「すごい光」", "レイヤー 2 / 0:01"]];
const steps = [[D + .4, D + 3.6, "開く前に、", "足りないものが並ぶ。", "作品に書かれた名前を、このPCと照合。"], [D + 3.6, D + 5.4, "場所のずれは、", "ボタンひとつで直る。", "届いたファイルは、そのまま。"], [D + 5.4, D + 9.6, "足りないものは、", "すぐ聞ける。", "名前が分かるから、相手も探せる。"], [D + 9.6, DEND, "もらって入れるたび、", "残りが減る。", ""]];
const button = (x, s, on) => rect(x, 470, 326, 56, on ? BLUE : "#fff", `rx="8" stroke="${on ? BLUE : "#a5a8af"}" stroke-width="2"`) + text(s, x + 163, 507, 26, on ? "#fff" : INK, { a: .5 });
const demo = cut(D, DEND, rect(0, 0, W, H, PAPER) + rise(D + .05, text("「受け取り診断」を入れると、", 60, 92, 50, INK, { font: "d" })) +
  steps.map(([a, b, s, u, v]) => cut(a, b, rise(a, text(s, 60, 220, 40, BLUE) + text(u, 60, 276, 40, BLUE) + text(v, 60, 326, 24, "#6b6a63", { font: "b" }), 14))).join("") +
    cut(D + .9, DEND, text("残り", 60, 400, 44, "#6b6a63")) +
  [[8, D + .9], [4, FIXES[0]], [3, FIXES[1]], [2, FIXES[2]], [1, FIXES[3]], [0, FIXES[4]]].map(([n, t], i, a) => cut(t, i < 5 ? a[i + 1][1] : DEND, anim(text(String(n), 0, 90, 270, n ? RED : "#13885a", { font: "d", a: .5 }), [[t, { x: 180, y: 540, s: 1.07 }, OUT], [t + .25, { s: 1 }]]))).join("") + cut(D + .9, DEND, text("件", 330, 630, 50, "#6b6a63")) +
  rise(D + .25, `<g transform="translate(520 142)">` + rect(6, 8, 700, 548, "#000", 'opacity=".12" rx="16"') + rect(0, 0, 700, 548, "#fff", `rx="16" stroke="${LINE}" stroke-width="2"`) + text("受け取り診断：カット12.aup2", 26, 38, 24, "#6b6a63", { font: "b" }) + rect(0, 56, 700, 2, LINE) + `</g>`) +
  needs.map(([a, b], i) => rise(D + .7 + i * .14, `<g transform="translate(520 ${206 + i * 78})">` + cut(D, FIXES[i], mark(false, 48, 38) + text(b, 92, 66, 21, "#6b6a63", { font: "b" })) + cut(FIXES[i], DEND, rect(2, 2, 696, 74, "#e2f3ea") + mark(true, 48, 38) + text("直った", 92, 66, 21, "#13885a", { font: "b" })) + text(a, 92, 36, 29, INK) + rect(20, 77, 660, 1, LINE) + `</g>`, 14)).join("") +
  `<g transform="translate(520 142)">` + cut(D + .9, FIXES[4] + .2, cut(D, D + 5.4, button(18, "素材の場所を直す", false)) + cut(D + 5.4, FIXES[4] + .2, button(18, "相手に聞く文をコピー", false)) + cut(D + 5.75, D + 6, button(18, "相手に聞く文をコピー", true)) + button(356, "もう一度調べる", false)) + cut(FIXES[0] - .1, FIXES[0] + .2, button(18, "素材の場所を直す", true)) + FIXES.slice(1).map(t => cut(t - .1, t + .15, button(356, "もう一度調べる", true))).join("") + `</g>` +
  cut(D + 5.9, D + 9.6, rect(520, 200, 702, 396, "#fff", 'opacity=".82"') + slide(D + 5.95, 560, 236, rect(0, 0, 610, 214, BLUE, 'rx="26"') + ["プロジェクト、ありがとうございます。", "・桜吹雪.png ・フォント「夜桜楷書」", "・動き「ふわふわ」 ・「すごい光」", "分かる範囲で教えてください。"].map((s, i) => text(s, 32, 54 + i * 44, 29, "#fff")).join("")) + slide(D + 7.5, 560, 486, `<g transform="translate(34 48) scale(.8)">${person(0, 0, "名人")}</g>` + rect(92, 0, 470, 82, "#fff", `rx="26" stroke="${LINE}" stroke-width="2"`) + text("ファイルと入手先、送ります！", 122, 53, 30, INK))) +
  pop(FIXES[4] + .25, 870, 640, rect(-332, -32, 664, 62, "#13885a", 'rx="10"') + text("チェックで見つかる問題は、もうありません", 0, 10, 27, "#fff", { a: .5 }), .8) +
  anim(cursorShape, [[D + 3.2, { x: 1240, y: 720, o: 0 }], [D + 3.25, { o: 1 }, INOUT], [FIXES[0] - .12, { x: 760, y: 644 }], [FIXES[0], { s: .8 }], [FIXES[0] + .12, { s: 1 }], [D + 5.2, {}], [D + 5.75, { s: .8 }], [D + 5.87, { s: 1 }], [D + 9.6, {}, INOUT], [FIXES[1] - .12, { x: 1110, y: 644 }], ...FIXES.slice(1).flatMap(t => [[t, { s: .8 }], [t + .12, { s: 1 }]]), [FIXES[4] + .4, {}, OUT], [FIXES[4] + .8, { x: 1250, y: 730, o: 0 }]]));
note("demo", D + 11.1);
shift = INTRO + OFF + NIGHT - DARK - RAGE + ARUARU + DEMO;

// ---- 8. ちゃんと、最高だった ----
const S8 = 24.2;
const payoff = cut(S7, S8 + PAY, wow(S7, S8 + PAY, false) +
  rise(S7 + .5, rect(0, 584, W, 136, INK, 'opacity=".78"') + `<circle cx="96" cy="652" r="32" fill="#13885a"/>` + path("M82 652L92 663L111 641", "none", 'stroke="#fff" stroke-width="7" stroke-linecap="round" stroke-linejoin="round"') + text("開いて確認。欠けなし。", 152, 640, 34, "#fff") + text("もう、探し回らなくていい。", 152, 692, 34, "#ffd9e4") + text("0:40", 1220, 668, 60, "#fff", { font: "d", a: 1 })));

shift += PAY;
// ---- 9. 締め ----
const lockup = rect(0, 0, W, H, PAPER) + rect(0, 0, 26, H, BLUE) + text("AviUtl2 プラグイン", 108, 206, 32, "#6b6a63");
const end = cut(S8, T, lockup + [..."受け取り診断"].map((c, i) => slam(S8 + .12 + i * .06, 182 + i * 160, 392, text(c, 0, 0, 158, INK, { font: "d", a: .5 }), 1.6, 0)).join("") +
  rise(S8 + .5, text("「なんか違う」になる前に、足りないものが分かる。", 108, 492, 44, INK)) + rise(S8 + .7, rect(108, 548, 470, 66, BLUE, 'rx="10"') + text("届いた .aup2 を、まず診断", 343, 592, 30, "#fff", { a: .5 })), 'data-last="1"');

const all = [intro, arrive, errors, uneasy, night, silence, rage, aruaru, rewind, demo, payoff, end].join("");
const label = "送り手のPCでは動くデータを開き、「パスを変更しますか？」にOKする。エラーは出ないのに、なんか違う。送り手の画面では、月夜の町にしだれ桜が揺れ、筆文字の題字が浮かんでいた。直しては、なんか違う、を繰り返すうちに朝になり、怒りは言葉にならない。独自アセット、フォントなどの共有あるあるを並べ、毎回完璧に引き継ぐのは無理だと認める。たとえば、使ったフォントを聞くと「かわいいやつです」。別の人は寝ている。そこで、開く前まで逆再生する。受け取り診断を入れると、開く前に足りないものが並び、直して調べ直すたびに残りが 8 件から 0 件まで減る。開いて欠けがないことも確かめ、その日のうちに納品できた";
const svg = `<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 ${W} ${H}" role="img" aria-label="${label}"><defs>${defs}</defs><style>${css}@media (prefers-reduced-motion:reduce){g{animation:none!important}svg>g{opacity:0}svg>g[data-last]{opacity:1}}</style>${rect(0, 0, W, H, INK)}${all}</svg>\n`;
mkdirSync("build", { recursive: true });
writeFileSync("build/teaser.svg", svg);

// 時刻を止めたコマを並べる。揺れ(.q1)は止めた位置のまま
mkdirSync("build", { recursive: true });
const page = (times, cols, w) => `<!doctype html><meta charset="utf-8"><style>body{margin:0;background:${INK};display:grid;grid-template-columns:repeat(${cols},${w}px);gap:8px;padding:8px}svg{display:block;width:${w}px}${times.map((t, i) => `.f${i} *{animation-delay:-${t}s!important;animation-play-state:paused!important}.f${i} .q1{animation:none!important}`).join("")}</style>` + times.map((t, i) => `<div class="f${i}">${svg}</div>`).join("");
writeFileSync("build/story.html", page([when.reveal, when.rage, when.card, when.demo], 2, 628));
console.log("teaser.svg", (svg.length / 1024).toFixed(0) + "KB");
