"use strict";

// パネルのウィンドウ。筐体を映し、操作を本体へ伝える。窓の移動や手前に出す扱いは C++ が受け持つ
const host = window.chrome?.webview;
const post = (message) => host?.postMessage(typeof message === "string" ? message : JSON.stringify(message));
let shownId = null;

const tell = (action, detail = {}) => post({ type: "panel", action, id: shownId, ...detail });
const preview = () => tell("preview", { values: [...view.state.values] });
const view = createBassView({
  change: (index, value) => tell("knob", { index, value }),
  preview,
  test: preview,
  close: () => tell("close"),
});
document.body.append(view.node);

const drum = createDrumView({
  hit: (pitch) => tell("hit", { pitch }),
  sample: (pitch, sample) => tell("sample", { pitch, ...sample }),
  reset: (pitch) => tell("reset", { pitch }),
  add: () => tell("add"),
  tell,
  close: () => tell("close"),
});
drum.node.hidden = true;
document.body.append(drum.node);
// ドラムは、部品の無い所を持つとウィンドウごと動く
drum.node.addEventListener("pointerdown", (event) => {
  if (!event.target.closest("button, .drum-knob, .drum-midi, .drum-tray")) dragWindow(drum.node, event);
});

// 上の帯を持つと、ウィンドウごと動く
view.node.addEventListener("pointerdown", (event) => {
  if (event.button !== 0 || event.target.closest(".bass-knob, .bass-pad, .bass-close")) return;
  if (event.clientY > view.node.getBoundingClientRect().height * 0.25) return;
  dragWindow(view.node, event);
});

function dragWindow(node, event) {
  if (event.button !== 0) return;
  node.setPointerCapture(event.pointerId);
  post("drag");
  const move = () => post("move");
  node.addEventListener("pointermove", move);
  node.addEventListener("lostpointercapture", () => node.removeEventListener("pointermove", move), { once: true });
}

// 操作し終えたら、キーの行き先を本体に戻す
addEventListener("pointerup", () => setTimeout(() => post("release"), 0));
addEventListener("keydown", (event) => {
  if (event.defaultPrevented) return;
  event.preventDefault();
  const { code, key, ctrlKey, shiftKey, altKey, metaKey, repeat } = event;
  tell("key", { key: { code, key, ctrlKey, shiftKey, altKey, metaKey, repeat } });
});
addEventListener("contextmenu", (event) => event.preventDefault());

host?.addEventListener("message", ({ data }) => {
  if (data.type === "led") return view.flash();
  if (data.type !== "state") return;
  const fresh = data.id !== shownId;
  shownId = data.id;
  const isDrum = data.kind === "drum";
  drum.node.hidden = !isDrum;
  view.node.style.display = isDrum ? "none" : "";
  if (isDrum) drum.show(data);
  else {
    view.show(data.values, fresh);
    view.flush();  // 窓が現れる前に描き終える
  }
  setTimeout(() => post("drawn"), 50);
});
post("ready");
