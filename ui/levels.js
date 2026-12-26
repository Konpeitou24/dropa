"use strict";

// 音量の見せ方。色が変わる位置(環境の「見た目」で変えられる)と、割れたことを知らせるランプ
const kFloorDb = -48;  // メーターの下の端
const kColorDefaults = { warn: -12, over: -3 };
const meterColors = { ...kColorDefaults, ...load("meterColors", {}) };
const lamps = new Set();
let wasPlaying = false;

// メーターの中の高さ(0〜1)
const meterAt = (db) => Math.min(1, Math.max(0, 1 - db / kFloorDb));

// 一度ついたら、押すか、次に再生するまで消えない
function createLamp() {
  const node = element("button", "lamp");
  node.type = "button";
  node.title = t("meter.lamp");
  node.addEventListener("click", () => node.classList.remove("over"));
  lamps.add(node);
  return node;
}

function lightLamp(node, truePeak) {
  if (truePeak > 1) node?.classList.add("over");
}

function followPlayback(playing) {
  if (playing && !wasPlaying) for (const node of lamps) node.classList.remove("over");
  wasPlaying = playing;
}

// ---- 色が変わる位置の調整(環境) ----
// 調整の目盛りは、上の方を大きく見せるために -36〜0dB
const kEditFloor = -36;
const kLimits = { warn: [-30, -3], over: [-20, -1] };
const editAt = (db) => (1 - db / kEditFloor) * 100;

function setMeterColor(name, db) {
  const [low, high] = kLimits[name];
  let value = Math.round(Math.min(high, Math.max(low, db)));
  // 黄は赤より下。重ならないように 2dB はあける
  value = name === "warn" ? Math.min(value, meterColors.over - 2) : Math.max(value, meterColors.warn + 2);
  meterColors[name] = value;
  applyMeterColors();
}

function applyMeterColors() {
  const root = document.documentElement.style;
  for (const name of ["warn", "over"]) {
    const db = meterColors[name];
    root.setProperty(`--${name}-at`, `${meterAt(db) * 100}%`);
    const handle = $(`meter-${name}`);
    handle.style.left = `${editAt(db)}%`;
    handle.querySelector("output").textContent = `${db} dB`;
    handle.setAttribute("aria-valuenow", String(db));
    $("meter-preview").style.setProperty(`--${name}-at`, `${editAt(db)}%`);
  }
  window.drawWave?.();
}

function buildMeterColors() {
  for (const name of ["warn", "over"]) {
    const handle = $(`meter-${name}`);
    handle.setAttribute("aria-label", t(`meter.${name}`));
    handle.title = t(`meter.${name}`);
    handle.addEventListener("pointerdown", (event) => {
      if (event.button !== 0) return;
      event.preventDefault();
      const start = meterColors[name], width = $("meter-preview").getBoundingClientRect().width;
      drag(handle, event, (dx) => setMeterColor(name, start - (dx / width) * kEditFloor), () => store("meterColors", meterColors));
    });
    handle.addEventListener("keydown", (event) => {
      const step = { ArrowLeft: -1, ArrowRight: 1 }[event.key];
      if (!step) return;
      event.preventDefault();
      event.stopPropagation();
      setMeterColor(name, meterColors[name] + step);
      store("meterColors", meterColors);
    });
  }
  $("meter-reset").addEventListener("click", () => {
    Object.assign(meterColors, kColorDefaults);
    applyMeterColors();
    store("meterColors", meterColors);
  });
  applyMeterColors();
}
buildMeterColors();
