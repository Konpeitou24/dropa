"use strict";

// 音源の画面(808 とドラムサンプラー)の本体の側。画面は別ウィンドウで、ここは何を映すかを決め、操作を曲に反映する。
// MIDI の編集欄とは別で、開くと言われたトラックを映し続ける
const bassPanel = { id: null, open: false, shown: "" };
const knobsOf = (track) => track.knobs808 ?? bassKnobs.map((knob) => knob.initial);
const bassKey = (track, pitch) => `808-${pitch}-${knobsOf(track).map((v) => v.toFixed(3)).join("-")}`;

// 曲の状態に合わせて映し直す。相手がいなくなった・別の音源になった時は隠す
// 出ている・隠れているは、音源の隣のボタンにも映す
function syncBassPanel() {
  queueMicrotask(showSoundButtons);
  const track = bassPanel.open && project ? trackOf(bassPanel.id) : null;
  const drum = !!track?.drum;
  if (!track || track.plugin || !(drum || track.bass808)) {
    bassPanel.open = false;
    if (bassPanel.shown) send("panel hide");
    bassPanel.shown = "";
    return;
  }
  const state = JSON.stringify(drum ? drumState(track) : { type: "state", id: track.id, values: knobsOf(track) });
  if (state !== bassPanel.shown) send(`panel show ${state}`);
  bassPanel.shown = state;
}

function openBassPanel(id) {
  bassPanel.id = id;
  bassPanel.open = true;
  syncBassPanel();
}

function closeBassPanel() {
  bassPanel.open = false;
  syncBassPanel();
}

function flashBass(id) {
  if (bassPanel.shown && id === bassPanel.id) send("panel led");
}

// パネルのウィンドウでの操作
function receivePanel(message) {
  const { action, id, index, value, key } = message;
  if (action === "close") return closeBassPanel();
  // 別ウィンドウで押されたキーも、本体で押したのと同じに扱う
  if (action === "key") return document.body.dispatchEvent(new KeyboardEvent("keydown", { ...key, bubbles: true, cancelable: true }));
  const track = trackOf(id);
  if (!track) return;
  if (track.drum) return receiveDrumPanel(track, message);
  if (action === "knob") send({ type: "set808", id, knob: index, value, commit: message.commit ?? true });
  if (action === "preview") audition(36, track);
}

