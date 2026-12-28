"use strict";

// パネルのウィンドウ。筐体を映し、操作を本体へ伝える。窓の移動や手前に出す扱いは C++ が受け持つ
const host = window.chrome?.webview;
const post = (message) => host?.postMessage(typeof message === "string" ? message : JSON.stringify(message));
let shownId = null;

const tell = (action, detail = {}) => post({ type: "panel", action, id: shownId, ...detail });
const preview = () => tell("preview", { values: [...view.state.values] });
const view = createBassView({
  change: (index, value, commit = true) => tell("knob", { index, value, commit }),
  preview,
  test: preview,
  close: () => tell("close"),
});
document.body.append(view.node);

const drum = createDrumView({
  hit: (pitch) => tell("hit", { pitch }),
  sample: (pitch, sample) => tell("sample", { pitch, ...sample }),
  reset: (pitch) => tell("reset", { pitch }),
  add: (sample) => tell("add", sample ?? {}),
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

// 触った後もキーはこの窓が受けて本体へ渡す(Space の再生・停止が、窓を移らずに効く)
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
  const asked = performance.now();
  const isDrum = data.kind === "drum";
  drum.node.hidden = !isDrum;
  view.node.style.display = isDrum ? "none" : "";
  if (isDrum) drum.show(data);
  else {
    view.show(data.values, fresh);
    view.flush();  // 窓が現れる前に描き終える
  }
  // 窓の大きさが替わるのを少し待ってから描き直し、描き終えてから知らせる(黒いままの窓を見せない)
  setTimeout(() => {
    // かかった時間は記録に残す(重さを調べるため)
    const done = () => {
      post("drawn");
      if (fresh) post(`took ${Math.round(performance.now() - asked)}`);
    };
    if (isDrum) drum.flush(done);
    else {
      view.flush();
      done();
    }
  }, 120);
});
post("ready");
