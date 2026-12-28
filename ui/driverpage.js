"use strict";

// ドライバスタジオ: 出し方(WASAPI 共有・排他・ASIO)、機器、レート、バッファを選ぶ。
// 選ぶたびに C++ が実際に開き直し、結果(遅れの長さと、選べる値)が返る
const audioChoice = { mode: "shared", device: "", input: "", rate: 0, frames: 0, ...load("audio", {}) };
let audioState = null;
let viewing = audioChoice.mode, listed = null;  // 開いているタブ(見るだけ)と、その機器の一覧

const sendAudio = (probe) => send({ type: "audioSettings", ...audioChoice, probe });

function changeAudio(changes) {
  Object.assign(audioChoice, changes);
  viewing = audioChoice.mode;
  store("audio", audioChoice);
  sendAudio(true);
  renderDriver();
}

function showDriver(open) {
  const opening = open && $("driver").hidden;
  $("driver").hidden = !open;
  if (!opening) return;
  viewing = audioChoice.mode;
  renderDriver();
  sendAudio(true);
}

function receiveAudio(data) {
  if (data.mode !== audioChoice.mode) return;  // 切り替える前の返事
  audioState = data;
  renderDriver();
}

function receiveDevices(data) {
  if (data.mode !== viewing) return;
  listed = data;
  renderDriver();
}

function deviceRows(list, chosen, choose) {
  if (!list.length) return [element("li", "driver-empty", t("driver.none"))];
  return list.map((place) => {
    const row = element("li"), button = element("button");
    button.setAttribute("aria-pressed", String(place.id === chosen));
    button.append(element("i"), element("span", "", place.name));
    button.addEventListener("click", () => choose(place.id));
    row.append(button);
    return row;
  });
}

const milliseconds = (value) => (value ? value.toFixed(1) : "—");

function renderDriver() {
  for (const button of $("driver-modes").children) {
    button.setAttribute("aria-pressed", String(button.dataset.mode === viewing));
    button.classList.toggle("in-use", button.dataset.mode === audioChoice.mode);
  }
  const looking = viewing !== audioChoice.mode;
  const state = !looking && audioState?.mode === viewing ? audioState : null;
  const list = looking && listed?.mode === viewing ? listed : state;
  const asio = viewing === "asio";
  $("driver").classList.toggle("waiting", !list);
  $("driver-failed").hidden = !state || state.ok;
  $("driver-test").disabled = !state?.ok;
  $("driver-panel").disabled = !state?.ok;

  const outputs = list?.outputs ?? [];
  // 選んだ機器が無い時は、実際に開いた機器を示す
  const used = looking ? null : state?.ok ? state.device : audioChoice.device;
  const use = (id) => changeAudio({ mode: viewing, device: id, rate: 0, frames: 0 });  // 選んだ時に初めて切り替わる
  $("driver-outputs").replaceChildren(...deviceRows(outputs, used, use));
  const inputs = list?.inputs ?? [];
  const input = looking ? null : inputs.some((place) => place.id === audioChoice.input) ? audioChoice.input : inputs[0]?.id;
  $("driver-inputs").replaceChildren(...deviceRows(inputs, input, (id) => {
    audioChoice.input = id;
    if (looking) return changeAudio({ mode: viewing, device: "", rate: 0, frames: 0 });
    store("audio", audioChoice);
    sendAudio(false);
    renderDriver();
  }));
  $("driver-input-latency").replaceChildren(...(asio && state?.inputLatency
    ? [milliseconds(state.inputLatency), element("small", "", "ms")] : []));

  $("driver-rates").replaceChildren(...(state?.rates ?? []).map((rate) => {
    const chip = element("button", "", `${rate / 1000} kHz`);
    chip.setAttribute("aria-pressed", String(rate === state.rate));
    chip.addEventListener("click", () => changeAudio({ rate }));
    return chip;
  }));
  $("driver-latency").replaceChildren(milliseconds(state?.ok ? state.latency : 0), element("small", "", "ms"));

  // バッファは棒の高さで見せる。低いほど遅れが小さい
  const sizes = [...new Set(state?.sizes ?? [])].sort((a, b) => a - b);
  const nearest = sizes.reduce((best, size) => (Math.abs(size - state.frames) < Math.abs(best - state.frames) ? size : best), sizes[0]);
  $("driver-sizes").replaceChildren(...sizes.map((size, index) => {
    const bar = element("button");
    bar.setAttribute("aria-pressed", String(size === nearest));
    bar.style.setProperty("--h", (index + 1) / sizes.length);
    bar.append(element("i"), element("span", "", size));
    bar.addEventListener("click", () => changeAudio({ frames: size }));
    return bar;
  }));
}

for (const button of $("driver-modes").children) {
  button.addEventListener("click", () => {
    if (button.dataset.mode === viewing) return;
    viewing = button.dataset.mode;
    listed = null;
    if (viewing !== audioChoice.mode) send({ type: "audioDevices", mode: viewing });
    renderDriver();
  });
}
$("driver-test").addEventListener("click", () => send({ type: "audioTest" }));
// 機器の設定画面から戻ったら、変わった値を読み直す。読み直しは設定画面を開いた後の1回だけ
// (開き直すたびに窓を出すドライバがあり、戻るたびに読み直すと、窓が出続ける)
let panelOpened = false;
$("driver-panel").addEventListener("click", () => { panelOpened = true; send({ type: "audioPanel" }); });
window.addEventListener("focus", () => {
  if (!panelOpened || $("driver").hidden || document.body.classList.contains("playing")) return;
  panelOpened = false;
  sendAudio(true);
});

sendAudio(false);
