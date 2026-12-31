"use strict";

// MIDI IN(本体の側)。選んだ機器の鍵盤やパッドを押すと、いま扱っているトラックで鳴らす。
// 機器への問い合わせは、端子を押すまで(または前に選んだ機器がある時まで)しない
const midiIn = { access: null, selected: load("midiInput", ""), denied: false, hit: null };

const midiState = () => ({
  list: midiIn.access ? [...midiIn.access.inputs.values()].map((input) => ({ id: input.id, name: input.name })) : midiIn.denied ? [] : null,
  selected: midiIn.selected, denied: midiIn.denied,
});

function listenMidi() {
  // 録音中で、選んだ機器がつながっていなければ、どの鍵盤からでも受ける
  const any = take?.midi && ![...midiIn.access.inputs.values()].some((input) => input.id === midiIn.selected);
  for (const input of midiIn.access.inputs.values()) input.onmidimessage = any || input.id === midiIn.selected ? playMidi : null;
}

function playMidi({ data: [status, pitch, velocity] }) {
  const kind = status & 0xf0, on = kind === 0x90 && velocity > 0;
  if (take?.midi && (kind === 0x90 || kind === 0x80)) send({ type: "midiNote", pitch, velocity, on });
  if (!on) return;
  const track = (take?.midi && trackOf(take.track)) || (bassPanel.shown && trackOf(bassPanel.id)) || rollTrack() || trackOf(selectedTrack);
  if (!track || track.audio) return;
  send({ type: "audition", id: track.id, pitch, velocity });
  if (track.drum) {
    midiIn.hit = { pitch, count: (midiIn.hit?.count ?? 0) + 1 };
    if (!take?.midi) recordHit(track, pitch, velocity);  // R で録っている時は、そちらに入る
  }
  syncBassPanel();
}

async function openMidi() {
  if (!midiIn.access) {
    try {
      midiIn.access = await navigator.requestMIDIAccess();
      midiIn.denied = false;
      midiIn.access.onstatechange = () => { listenMidi(); syncBassPanel(); };
    } catch {
      midiIn.denied = true;
    }
  }
  if (midiIn.access) listenMidi();
  syncBassPanel();
}

function pickMidi(id) {
  midiIn.selected = id;
  store("midiInput", id);
  if (midiIn.access) listenMidi();
  syncBassPanel();
}

if (midiIn.selected) openMidi();
