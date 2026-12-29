"use strict";

// ドラムサンプラーの画面(本体の側)。別ウィンドウは 808 と同じものを使い、ここは映す中身と操作の反映を受け持つ。
// 勝手には開かない(開くのはボタンを押した時)
let drumPanelOpen = load("drumPanelOpen", false);

// 段の並びの決まった組。画面の PRESET で送る
const kDrumPresets = [["BASIC", kBasicRows], ["ACOUSTIC", [36, 37, 38, 41, 42, 43, 44, 45, 46, 47, 48, 49, 50, 51]],
  ["PERC", [36, 38, 39, 42, 46, 54, 81, 82]], ["FULL", kDrumPads.map((pad) => pad.pitch)]];
const drumRec = { on: false, beat: 0, at: 0, playing: false };
let drumWave = null;
let drumMonitor = load("drumMonitor", false);  // つまみを回した後に試し鳴らしをするか(PREVIEW)

function presetOf(track) {
  const rows = (track.rows?.length ? track.rows : kBasicRows).filter((p) => p < kFirstCustom);
  const at = kDrumPresets.findIndex(([, list]) => list.length === rows.length && list.every((p) => rows.includes(p)));
  return at < 0 ? { number: 0, name: "USER" } : { number: at + 1, name: kDrumPresets[at][0] };
}
// 音量のつまみ ↔ 倍率。左端は無音、右端は +6dB
const knobGain = (value) => (value <= 0 ? 0 : 10 ** ((value * 54 - 48) / 20));
const gainKnob = (gain) => (gain <= 0 ? 0 : Math.max(0, Math.min(1, (20 * Math.log10(gain) + 48) / 54)));

// SWING でずれた後の位置(src/core/Schedule.cpp と同じ式)。鍵盤のランプを音に合わせる
function swung(beat, swing) {
  const base = Math.floor(beat * 2) / 2, at = beat - base, late = swing * 0.125;
  return base + (at < 0.25 ? (at * (0.25 + late)) / 0.25 : 0.25 + late + ((at - 0.25) * (0.25 - late)) / 0.25);
}

function drumState(track) {
  return {
    type: "state", kind: "drum", id: track.id, midi: midiState(), hit: midiIn.hit,
    resonator: track.resonator, swing: track.swing ?? 0,
    notes: track.notes.map((n) => [n[0], swung(n[1], track.swing ?? 0)]), beat: drumRec.playing ? drumRec.beat : 0, mute: !!track.mute, volume: gainKnob(track.volume ?? 1), bpm: project.bpm,
    playing: drumRec.playing, rec: drumRec.on, monitor: drumMonitor, preset: presetOf(track),
    wave: drumWave?.id === track.id ? drumWave : null,
    pads: shownPads(track).map((pad) => ({ pitch: pad.pitch, key: pad.custom ? "custom" : pad.key, name: padLabel(track, pad), file: track.pads?.[pad.pitch]?.[1], notes: track.notes.filter((n) => n[0] === pad.pitch).length, knobs: track.padKnobs?.[pad.pitch], mix: track.padMix?.[pad.pitch] })),
    text: { add: t("drum.add"), none: t("midi.none"), denied: t("midi.denied"), close: t("roll.close") },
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
function receiveDrumPanel(track, { action, pitch, name, rate, channels, pcm, device, value, values, resonator, volume, pan, commit = true, step }) {
  const channel = (change, done = true) => {
    const { volume, pan, mute, solo } = track;
    send({ type: "setChannel", id: track.id, volume, pan, mute, solo, ...change, commit: done });
  };
  if (action === "hit") { audition(pitch, track); recordHit(track, pitch); }
  else if (action === "power") channel({ mute: !track.mute });
  else if (action === "volume") channel({ volume: knobGain(value) }, commit);
  else if (action === "tempo") send({ type: "setBpm", bpm: Math.round(40 + value * 200), commit });
  else if (action === "swing") send({ type: "setSwing", id: track.id, value, commit });
  else if (action === "shape") { send({ type: "setPadKnobs", id: track.id, pitch, values }); send({ type: "padWave", id: track.id, pitch }); if (drumMonitor) audition(pitch, track); }
  else if (action === "padMix") {
    send({ type: "setPadMix", id: track.id, pitch, volume, pan, commit });
    if (commit) { send({ type: "padWave", id: track.id, pitch }); if (drumMonitor) audition(pitch, track); }
  }
  else if (action === "resonator") { send({ type: "setResonator", id: track.id, values }); send({ type: "padWave", id: track.id, pitch }); if (drumMonitor) audition(pitch, track); }
  else if (action === "monitor") { drumMonitor = !drumMonitor; store("drumMonitor", drumMonitor); syncBassPanel(rollTrack()); }
  else if (action === "select") {
    if (values) {  // 回している途中: 曲の音も追いかける(履歴に残すのは離した時)
      send({ type: "setPadKnobs", id: track.id, pitch, values, commit: false });
      send({ type: "setResonator", id: track.id, values: resonator, commit: false });
    }
    send({ type: "padWave", id: track.id, pitch, values, resonator });
  }
  else if (action === "preset") {
    const at = presetOf(track).number - 1;
    const rows = kDrumPresets[at < 0 ? 0 : (at + step + kDrumPresets.length) % kDrumPresets.length][1];
    send({ type: "setRows", id: track.id, rows: [...rows, ...(track.rows ?? []).filter((p) => p >= kFirstCustom)] });
  }
  else if (action === "play") send({ type: "togglePlay" });
  else if (action === "rec") { drumRec.on = !drumRec.on; syncBassPanel(rollTrack()); }
  else if (action === "add") {
    const at = addPad();  // ファイルを落とした時は、足した段にその音を入れる
    if (at && pcm) send({ type: "setSample", id: track.id, pitch: at, name, rate, channels, pcm });
  }
  else if (action === "midi") openMidi();
  else if (action === "midiPick") pickMidi(device);
  else if (action === "rename") send({ type: "renamePad", id: track.id, pitch, name });
  else if (action === "remove") {  // 段ごと消す。置いた音と読み込んだ音も一緒に(元に戻すは1回)
    const shown = shownPads(track).map((pad) => pad.pitch);
    if (shown.length > 1) send({ type: "removePad", id: track.id, pitch, rows: shown.filter((p) => p !== pitch) });
  }
  else if (action === "sample") send({ type: "setSample", id: track.id, pitch, name, rate, channels, pcm });
  else if (action === "reset") send({ type: "setSample", id: track.id, pitch });
  else return false;
  return true;
}

// REC が点いていて再生中なら、叩いた所を 1/16 に寄せて書き込む
function recordHit(track, pitch) {
  if (!drumRec.on || !drumRec.playing) return;
  const beat = Math.round((drumRec.beat + ((performance.now() - drumRec.at) / 60000) * project.bpm) * 4) / 4;
  if (track.notes.some((n) => n[0] === pitch && Math.abs(n[1] - beat) < 0.01)) return;
  const end = Math.max(beat, ...track.notes.map((n) => n[1])) + 1;
  send({ type: "setNotes", track: track.id, from: 0, to: end, notes: [...track.notes, [pitch, beat, 0.25, 0, 100]] });
}

// 再生の位置(拍が変わるたびに届く)と、本体が作った波形
function drumMessage(data) {
  if (data.type === "transport") {
    const changed = drumRec.playing !== data.playing;
    Object.assign(drumRec, { playing: data.playing, beat: data.beat, at: performance.now() });
    if (changed || (data.playing && drumPanelOpen)) syncBassPanel(rollTrack());
  } else {
    drumWave = { id: data.id, pitch: data.pitch, peaks: data.peaks };
    syncBassPanel(rollTrack());
  }
}
