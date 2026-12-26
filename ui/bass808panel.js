"use strict";

// 808ベースの操作パネル(本体の側)。パネルは別ウィンドウで、ここは何を映すかを決め、操作を曲に反映する
const bassPanel = { id: null, open: load("bassPanelOpen", true), shown: "" };
const knobsOf = (track) => track.knobs808 ?? bassKnobs.map((knob) => knob.initial);
const bassKey = (track, pitch) => `808-${pitch}-${knobsOf(track).map((v) => v.toFixed(3)).join("-")}`;

// 鍵盤画面に出ているトラックに合わせる。track が null なら隠す
function syncBassPanel(track) {
  const has = !!track && !track.drum && !!track.bass808;
  const button = $("instrument-ui");
  button.hidden = !has;
  button.setAttribute("aria-pressed", String(bassPanel.open));
  if (!has || !bassPanel.open) {
    if (bassPanel.shown) send("panel hide");
    bassPanel.shown = "";
    return;
  }
  bassPanel.id = track.id;
  const state = JSON.stringify({ type: "state", id: track.id, values: knobsOf(track) });
  if (state !== bassPanel.shown) send(`panel show ${state}`);
  bassPanel.shown = state;
}

function flashBass(id) {
  if (bassPanel.shown && id === bassPanel.id) send("panel led");
}

function toggleBassPanel(open = !bassPanel.open) {
  bassPanel.open = open;
  store("bassPanelOpen", open);
  syncBassPanel(rollTrack());
}

// パネルのウィンドウでの操作
function receivePanel({ action, id, index, value, values, key }) {
  if (action === "close") return toggleBassPanel(false);
  // 別ウィンドウで押されたキーも、本体で押したのと同じに扱う
  if (action === "key") return document.body.dispatchEvent(new KeyboardEvent("keydown", { ...key, bubbles: true, cancelable: true }));
  const track = trackOf(id);
  if (!track) return;
  if (action === "knob") send({ type: "set808", id, knob: index, value });
  if (action === "preview") previewPad({ ...track, knobs808: values }, 36);
}

$("instrument-ui").addEventListener("click", () => toggleBassPanel());
