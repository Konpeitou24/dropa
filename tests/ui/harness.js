// Serves ui/ over HTTP and stands in for the C++ side, so the UI can run in a plain browser.
const http = require("node:http");
const fs = require("node:fs");
const path = require("node:path");
const { chromium } = require("playwright");

const root = path.join(__dirname, "..", "..", "ui");
const types = { ".html": "text/html", ".js": "text/javascript", ".css": "text/css", ".svg": "image/svg+xml", ".woff2": "font/woff2" };

function track(id, name, notes) {
  return { id, name, notes, volume: 1, pan: 0, mute: false, solo: false, column: -1, row: -1, drum: false };
}

// 8 bars with a drum track and a chord track
function demoProject() {
  const chords = [[53, 57, 60, 64], [55, 59, 62, 65], [52, 55, 59, 62], [57, 60, 64, 67]];
  const keys = [], drums = [];
  for (let bar = 0; bar < 8; bar++) {
    for (const pitch of chords[bar % 4]) keys.push([pitch + 12, bar * 4, 3.5, 0, 100]);
    for (let beat = 0; beat < 4; beat++) drums.push([beat % 2 ? 38 : 36, bar * 4 + beat, 0.25, 0, 100]);
  }
  return { name: "demo", bpm: 120, path: "demo", master: 1, dirty: false, saveFailed: false,
    tracks: [track(1, "Drums", drums), track(2, "Chords", keys)] };
}

// Runs in the page before the UI scripts
function stub({ project, plugins, early }) {
  let listener;
  const reply = (data) => setTimeout(() => listener({ data }), 0);
  window.sent = [];
  window.deliver = reply;
  window.chrome = { webview: {
    addEventListener: (type, handler) => {
      listener = handler;
      for (const data of early) handler({ data });  // 画面の読み込み中に届く知らせ
    },
    postMessage: (message) => {
      window.sent.push(message);
      if (message[0] !== "{") return;
      const request = JSON.parse(message);
      if (request.type === "ready") reply({ type: "state", project });
      if (request.type === "scanPlugins") reply({ type: "plugins", ...plugins });
    },
  } };
}

async function start() {
  const server = http.createServer((request, response) => {
    const file = path.join(root, path.normalize(new URL(request.url, "http://x").pathname));
    fs.readFile(file, (error, body) => {
      response.writeHead(error ? 404 : 200, { "Content-Type": types[path.extname(file)] ?? "application/octet-stream" });
      response.end(body);
    });
  });
  await new Promise((done) => server.listen(0, "127.0.0.1", done));
  const browser = await chromium.launch();
  const plugins = { standard: ["C:\\VST3"], missing: [], instruments: [],
    effects: [{ path: "C:/b.vst3", classId: "B", name: "Bright", vendor: "Maker" }, { path: "C:/a.vst3", classId: "A", name: "Air", vendor: "A very long maker name" }],
    plugins: ["Amp", "Synth"].map((name) => ({ name, path: `C:\\VST3\\${name}.vst3` })) };

  return {
    // A fresh page with the editor open. Page errors are collected in page.errors.
    async open(size = { width: 1280, height: 720 }, file = "index.html", early = []) {
      const context = await browser.newContext({ viewport: size });
      const page = await context.newPage();
      page.errors = [];
      page.on("pageerror", (error) => page.errors.push(error.message));
      await page.addInitScript(stub, { project: demoProject(), plugins, early });
      // GitHub の確認機には GPU が無く、ドラムの画面を1コマ塗るのに1分近くかかる。そこでは塗る命令だけを空にする
      if (process.env.CI) await page.addInitScript(() => {
        const draw = WebGL2RenderingContext.prototype.drawArrays;
        WebGL2RenderingContext.prototype.drawArrays = function (...args) { if (this.canvas.className !== "drum-face") draw.apply(this, args); };
      });
      await page.goto(`http://127.0.0.1:${server.address().port}/${file}`);
      if (file === "index.html") await page.locator(".lane").first().waitFor();
      return page;
    },
    async stop() {
      await browser.close();
      server.close();
    },
  };
}

module.exports = { start, demoProject };
