"use strict";

// 音量の見せ方。色が変わる位置(環境の「見た目」で変えられる)と、割れたことを知らせるランプ
const kFloorDb = -48;  // メーターの下の端
const kColorDefaults = { warn: -12, over: -3 };
const meterColors = { ...kColorDefaults, ...load("meterColors", {}) };
// ランプの時間(秒)。hold は超えなくなってから点いている長さ、fade は徐々に消える長さ
const kTimeDefaults = { hold: 0.5, fade: 0 };
const kTimeLimits = { hold: [0.1, 3], fade: [0, 2] };
const meterTimes = { ...kTimeDefaults, ...load("meterTimes", {}) };

// メーターの中の高さ(0〜1)
const meterAt = (db) => Math.min(1, Math.max(0, 1 - db / kFloorDb));

// 超えている間と、そのあと少しだけつく。時間で消えるので、つきっぱなしにはならない
function createLamp() {
  const node = element("span", "lamp");
  node.title = t("meter.lamp");
  return node;
}

function lightLamp(node, truePeak) {
  if (!node || truePeak <= 1) return;
  node.classList.add("over");
  clearTimeout(node.holdTimer);
  node.holdTimer = setTimeout(() => node.classList.remove("over"), meterTimes.hold * 1000);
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

// ---- ランプの時間の調整(環境) ----
// 見本のランプを、今の設定で一度光らせる
function tryLamp() {
  lightLamp($("meter-sample"), 2);
}

function setMeterTime(name, seconds) {
  const [low, high] = kTimeLimits[name];
  meterTimes[name] = Math.round(Math.min(high, Math.max(low, seconds)) * 10) / 10;
  applyMeterTimes();
}

function applyMeterTimes() {
  document.documentElement.style.setProperty("--lamp-fade", `${meterTimes.fade}s`);
  for (const name of ["hold", "fade"]) {
    const track = $(`meter-${name}`);
    track.style.setProperty("--v", meterTimes[name] / kTimeLimits[name][1]);
    track.setAttribute("aria-valuenow", String(meterTimes[name]));
    $(`meter-${name}-value`).textContent = t("meter.seconds", meterTimes[name].toFixed(1));
  }
}

function commitMeterTimes() {
  store("meterTimes", meterTimes);
  tryLamp();
}

function buildMeterTimes() {
  for (const name of ["hold", "fade"]) {
    const track = $(`meter-${name}`);
    track.setAttribute("aria-label", t(`meter.${name}`));
    track.addEventListener("pointerdown", (event) => {
      if (event.button !== 0) return;
      event.preventDefault();
      const box = track.getBoundingClientRect();
      const at = (x) => setMeterTime(name, ((x - box.x) / box.width) * kTimeLimits[name][1]);
      at(event.clientX);
      drag(track, event, (dx) => at(event.clientX + dx), commitMeterTimes);
    });
    track.addEventListener("keydown", (event) => {
      const step = { ArrowLeft: -0.1, ArrowRight: 0.1 }[event.key];
      if (!step) return;
      event.preventDefault();
      event.stopPropagation();
      setMeterTime(name, meterTimes[name] + step);
      commitMeterTimes();
    });
  }
  $("meter-sample").addEventListener("click", tryLamp);
  applyMeterTimes();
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
    Object.assign(meterTimes, kTimeDefaults);
    applyMeterColors();
    applyMeterTimes();
    store("meterTimes", meterTimes);
    store("meterColors", meterColors);
  });
  applyMeterColors();
}
buildMeterColors();
buildMeterTimes();
