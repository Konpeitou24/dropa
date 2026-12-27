"use strict";

// ドラムサンプラーの画面(本体の側)。別ウィンドウは 808 と同じものを使い、ここは映す中身と操作の反映を受け持つ。
// 勝手には開かない(開くのはボタンを押した時)
let drumPanelOpen = load("drumPanelOpen", false);

function drumState(track) {
  const style = document.querySelector(`#tracks .track[data-id="${track.id}"]`);
  return {
    type: "state", kind: "drum", id: track.id, midi: midiState(), hit: midiIn.hit,
    color: (style && getComputedStyle(style).getPropertyValue("--tc").trim()) || "#d98f6b",
    pads: shownPads(track).map((pad) => ({ pitch: pad.pitch, key: pad.custom ? "custom" : pad.key, name: padLabel(track, pad), file: track.pads?.[pad.pitch]?.[1] })),
    text: { load: t("drum.panelLoad"), reset: t("drum.panelReset"), play: t("drum.panelPlay"), add: t("drum.add"), none: t("midi.none"), denied: t("midi.denied"), close: t("roll.close"),
      tooLong: t("error.sampleLong"), broken: t("error.sample") },
  };
}

function setDrumPanel(open) {
  drumPanelOpen = open;
  store("drumPanelOpen", open);
  syncBassPanel(rollTrack());
}

// そのトラックの画面を開く。鍵盤が別のトラックか閉じていれば、先に合わせる
function openDrumPanel(id) {
  if (focus?.track !== id) {
    if (focus) moveFocus(id);
    else setFocus(id, 0, 8);
  }
  if (!rollOpen()) openRoll();
  setDrumPanel(true);
}

// ドラムの画面だけの操作。それ以外は false
function receiveDrumPanel(track, { action, pitch, name, rate, channels, pcm, device }) {
  if (action === "hit") audition(pitch, track);
  else if (action === "add") addPad();
  else if (action === "midi") openMidi();
  else if (action === "midiPick") pickMidi(device);
  else if (action === "sample") send({ type: "setSample", id: track.id, pitch, name, rate, channels, pcm });
  else if (action === "reset") send({ type: "setSample", id: track.id, pitch });
  else return false;
  return true;
}
