"use strict";

// 808ベースの操作パネル(本体の側)。パネルは別ウィンドウで、ここは何を映すかを決め、操作を曲に反映する
const bassPanel = { id: null, open: load("bassPanelOpen", true), shown: "" };
const knobsOf = (track) => track.knobs808 ?? bassKnobs.map((knob) => knob.initial);
const bassKey = (track, pitch) => `808-${pitch}-${knobsOf(track).map((v) => v.toFixed(3)).join("-")}`;

// 鍵盤画面に出ているトラックに合わせる。track が null なら隠す
function syncBassPanel(track) {
  const drum = !!track?.drum, has = drum || !!track?.bass808;
  const open = drum ? drumPanelOpen : bassPanel.open;
  const button = $("instrument-ui");
  button.hidden = !has;
  button.setAttribute("aria-pressed", String(open));
  button.title = t(drum ? "drum.show" : "bass.show");
  button.setAttribute("aria-label", button.title);
  if (!has || !open) {
    if (bassPanel.shown) send("panel hide");
    bassPanel.shown = "";
    return;
  }
  bassPanel.id = track.id;
  const state = JSON.stringify(drum ? drumState(track) : { type: "state", id: track.id, values: knobsOf(track) });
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
function receivePanel(message) {
  const { action, id, index, value, key } = message;
  if (action === "close") return trackOf(bassPanel.id)?.drum ? setDrumPanel(false) : toggleBassPanel(false);
  // 別ウィンドウで押されたキーも、本体で押したのと同じに扱う
  if (action === "key") return document.body.dispatchEvent(new KeyboardEvent("keydown", { ...key, bubbles: true, cancelable: true }));
  const track = trackOf(id);
  if (!track) return;
  if (track.drum) return receiveDrumPanel(track, message);
  if (action === "knob") send({ type: "set808", id, knob: index, value, commit: message.commit ?? true });
  if (action === "preview") audition(36, track);
}

$("instrument-ui").addEventListener("click", () => (rollTrack()?.drum ? setDrumPanel(!drumPanelOpen) : toggleBassPanel()));
