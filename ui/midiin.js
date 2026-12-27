"use strict";

// MIDI IN(本体の側)。選んだ機器の鍵盤やパッドを押すと、いま扱っているトラックで鳴らす。
// 機器への問い合わせは、端子を押すまで(または前に選んだ機器がある時まで)しない
const midiIn = { access: null, selected: load("midiInput", ""), denied: false, hit: null };

const midiState = () => ({
  list: midiIn.access ? [...midiIn.access.inputs.values()].map((input) => ({ id: input.id, name: input.name })) : midiIn.denied ? [] : null,
  selected: midiIn.selected, denied: midiIn.denied,
});

function listenMidi() {
  for (const input of midiIn.access.inputs.values()) input.onmidimessage = input.id === midiIn.selected ? playMidi : null;
}

function playMidi({ data: [status, pitch, velocity] }) {
  if ((status & 0xf0) !== 0x90 || !velocity) return;
  const track = (bassPanel.shown && trackOf(bassPanel.id)) || rollTrack();
  if (!track) return;
  send({ type: "audition", id: track.id, pitch });
  if (track.drum) {
    midiIn.hit = { pitch, count: (midiIn.hit?.count ?? 0) + 1 };
    recordHit(track, pitch);
  }
  syncBassPanel(rollTrack());
}

async function openMidi() {
  if (!midiIn.access) {
    try {
      midiIn.access = await navigator.requestMIDIAccess();
      midiIn.denied = false;
      midiIn.access.onstatechange = () => { listenMidi(); syncBassPanel(rollTrack()); };
    } catch {
      midiIn.denied = true;
    }
  }
  if (midiIn.access) listenMidi();
  syncBassPanel(rollTrack());
}

function pickMidi(id) {
  midiIn.selected = id;
  store("midiInput", id);
  if (midiIn.access) listenMidi();
  syncBassPanel(rollTrack());
}

if (midiIn.selected) openMidi();
