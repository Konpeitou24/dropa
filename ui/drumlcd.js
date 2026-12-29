"use strict";

// ドラムの画面の液晶。文字も波形も、粗い升目を1粒ずつ光らせて描く。
// 英数字は 5×7 の字形を自前で持ち、ほかの文字(ファイル名の日本語など)は小さく描いてから粒にする
const kLcdFont = Object.fromEntries(("0:0E11131519110E 1:040C040404040E 2:0E11010204081F 3:1F02040201110E 4:02060A121F0202 5:1F101E0101110E " +
  "6:0608101E11110E 7:1F010204080808 8:0E11110E11110E 9:0E11110F01020C A:0E11111F111111 B:1E11111E11111E C:0E11101010110E D:1C12111111121C " +
  "E:1F10101E10101F F:1F10101E101010 G:0E11101713110F H:1111111F111111 I:0E04040404040E J:0702020202120C K:11121418141211 L:1010101010101F " +
  "M:111B1515111111 N:11111915131111 O:0E11111111110E P:1E11111E101010 Q:0E11111115120D R:1E11111E141211 S:0F10100E01011E T:1F040404040404 " +
  "U:1111111111110E V:11111111110A04 W:11111115151B11 X:11110A040A1111 Y:11110A04040404 Z:1F01020408101F +:0004041F040400 -:0000001F000000 " +
  ".:00000000000C0C ::000C0C000C0C00 /:01010204081010 >:08040201020408 <:02040810080402 #:0A0A1F0A1F0A0A _:0000000000001F %:18190204081303 ?:0E110102040004")
  .split(" ").map((entry) => [entry[0], entry.slice(2).match(/../g).map((row) => parseInt(row, 16))]));

function createDrumLcd() {
  const canvas = document.createElement("canvas");
  canvas.className = "drum-lcd";
  const kWide = 200, kHigh = 104, kLeft = 4, kTop = 2;  // 文字を置く升目と、ガラスの端までの余白
  const kAll = { x: kWide + kLeft * 2, y: kHigh + kTop * 2 };
  const view = canvas.getContext("2d");
  const lit = document.createElement("canvas"), dark = document.createElement("canvas");  // 光っている粒と、消えている粒
  const g = lit.getContext("2d");
  const small = document.createElement("canvas");
  Object.assign(small, { width: kWide, height: 16 });
  const sg = small.getContext("2d", { willReadFrequently: true });
  let dot = 1;
  const put = (x, y, w = 1, h = 1) => {
    for (let i = x; i < x + w; i++) for (let j = y; j < y + h; j++) g.fillRect((i + kLeft) * dot, (j + kTop) * dot, dot * 0.82, dot * 0.82);
  };

  // 左上が (x, y)。scale は1粒を何粒にするか。描いた幅を返す
  function text(value, x, y, scale = 1) {
    let at = x;
    for (const letter of String(value).toUpperCase()) {
      const glyph = kLcdFont[letter];
      if (glyph) glyph.forEach((row, j) => { for (let i = 0; i < 5; i++) if (row & (16 >> i)) put(at + i * scale, y + j * scale, scale, scale); });
      else if (letter !== " ") {
        sg.clearRect(0, 0, 16, 16);
        sg.font = "bold 8px Meiryo, sans-serif";
        sg.textBaseline = "top";
        sg.fillText(letter, 0, 0);
        const pixels = sg.getImageData(0, 0, 8, 9).data;
        for (let j = 0; j < 9; j++) for (let i = 0; i < 8; i++) if (pixels[(j * 8 + i) * 4 + 3] > 100) put(at + i * scale, y + j * scale - scale, scale, scale);
        at += 3 * scale;
      }
      at += 6 * scale;
    }
    return at - x;
  }
  const width = (value) => [...String(value).toUpperCase()].reduce((sum, c) => sum + (kLcdFont[c] || c === " " ? 6 : 9), 0);

  // info: { preset, status, title, source, peaks, values: [[名前, 値]] }
  function draw(info) {
    const box = canvas.getBoundingClientRect();
    if (!box.width) return;
    const scale = devicePixelRatio || 1;
    dot = Math.max(1, (box.width * scale) / kAll.x);
    const wide = Math.round(kAll.x * dot), high = Math.round(kAll.y * dot);
    if (canvas.width !== wide || canvas.height !== high) {
      Object.assign(canvas, { width: wide, height: high });
      Object.assign(lit, { width: wide, height: high });
      Object.assign(dark, { width: wide, height: high });
      const d = dark.getContext("2d");
      d.fillStyle = "rgba(255, 122, 40, 0.085)";
      for (let i = 0; i < kAll.x; i++) for (let j = 0; j < kAll.y; j++) d.fillRect(i * dot, j * dot, dot * 0.82, dot * 0.82);
    }
    g.clearRect(0, 0, wide, high);
    g.fillStyle = "#ff8c2c";
    text(info.preset, 3, 3);
    text(info.status, kWide - 3 - width(info.status), 3);
    put(0, 13, kWide, 1);
    let title = String(info.title);
    while (width(title) * 2 > kWide - 6 && title.length > 1) title = title.slice(0, -1);
    text(title, 3, 18, 2);
    text(info.source, 3, 36);
    // 波形: 中心線と、列ごとの最小から最大まで
    const middle = 61, half = 18, peaks = info.peaks ?? [];
    const top = Math.max(0.05, ...peaks.map(Math.abs));
    for (let x = 0; x < kWide; x += 1) {
      const i = Math.floor((x * peaks.length) / 2 / kWide) * 2;
      const high = Math.round(((peaks[i + 1] ?? 0) / top) * half), low = Math.round(((peaks[i] ?? 0) / top) * half);
      put(x, middle - high, 1, high - low + 1);
    }
    put(0, 81, kWide, 1);
    info.values.forEach(([label, value], i) => {
      const x = 6 + (i % 4) * 50, y = 85 + Math.floor(i / 4) * 10;  // 上の段は音、下の段は形
      text(label, x, y);
      text(value, x + width(label) + 3, y);
    });
    shine();
  }

  // 消えている粒 → 広いにじみ → 近いにじみ → 粒 → 芯の白み の順に重ねて、自分で光っているように見せる
  function shine() {
    view.clearRect(0, 0, canvas.width, canvas.height);
    view.drawImage(dark, 0, 0);
    view.globalCompositeOperation = "lighter";
    for (const [blur, alpha] of [[7, 0.5], [1.8, 0.65], [0, 1], [0, 0.22]]) {
      view.filter = blur ? `blur(${blur * dot}px)` : "none";
      view.globalAlpha = alpha;
      view.drawImage(lit, 0, 0);
    }
    view.filter = "none";
    view.globalAlpha = 1;
    view.globalCompositeOperation = "source-over";
  }
  return { node: canvas, draw };
}
