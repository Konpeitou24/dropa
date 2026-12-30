"use strict";

// 先読みできた波形を、並びの画面のノートの後ろに薄く出す。小節は「すっ」と現れ、作り直す小節は消える
const trackWaves = new Map();  // トラックの id -> 小節ごとの { peaks, born }
const kWaveAppear = 160;  // ミリ秒
let waveFrame = 0;

function receiveWaves(tracks) {
  const now = performance.now();
  for (const { id, bars, set } of tracks) {
    if (!bars) { trackWaves.delete(id); continue; }
    const list = trackWaves.get(id) ?? [];
    list.length = bars;
    for (const [bar, peaks] of set) list[bar] = peaks ? { peaks, born: now } : null;
    trackWaves.set(id, list);
  }
  drawTrackWaves();
}

function clearTrackWaves() {
  trackWaves.clear();
}

function drawTrackWaves() {
  if (waveFrame) return;
  waveFrame = requestAnimationFrame(paintTrackWaves);
}

function paintTrackWaves() {
  waveFrame = 0;
  const count = barsInView(), now = performance.now(), ratio = devicePixelRatio || 1;
  let appearing = false;
  for (const item of $("tracks").querySelectorAll(".track:not(.leaving)")) {
    const canvas = item.querySelector(".track-wave");
    const width = Math.round(canvas.clientWidth * ratio), height = Math.round(canvas.clientHeight * ratio);
    if (!width || !height || !count) continue;
    if (canvas.width !== width || canvas.height !== height) Object.assign(canvas, { width, height });
    const pen = canvas.getContext("2d");
    pen.clearRect(0, 0, width, height);
    const list = trackWaves.get(Number(item.dataset.id));
    if (!list) continue;
    pen.fillStyle = getComputedStyle(canvas).color;
    const perBar = width / count, middle = height / 2;
    for (let bar = Math.max(0, Math.floor(viewBar)); bar < Math.min(list.length, viewBar + count); bar++) {
      const wave = list[bar];
      if (!wave) continue;
      const shown = Math.min(1, (now - wave.born) / kWaveAppear);
      appearing ||= shown < 1;
      pen.globalAlpha = (item.classList.contains("audio") ? 0.85 : 0.07) * shown;  // 録った音は、波形が主役
      const left = (bar - viewBar) * perBar, size = wave.peaks.length;
      // 画面の1点ごとに、そこに入る区間の一番大きい値を出す
      for (let x = Math.floor(left); x < left + perBar; x++) {
        const from = Math.max(0, Math.floor(((x - left) / perBar) * size));
        const to = Math.min(size, Math.max(from + 1, Math.ceil(((x + 1 - left) / perBar) * size)));
        let peak = 0;
        for (let i = from; i < to; i++) peak = Math.max(peak, wave.peaks[i]);
        if (!peak || x < left - 0.5) continue;
        const half = Math.max(0.5, Math.sqrt(peak / 255) * (middle - ratio));  // 小さい音も見えるように
        pen.fillRect(x, middle - half, 1, half * 2);
      }
    }
  }
  if (appearing) drawTrackWaves();
}
