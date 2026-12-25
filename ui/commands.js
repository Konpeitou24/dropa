"use strict";

// 「何ができるか」の一覧。ボタンもキー操作も、必ずここを通して実行する。
// どのキーで呼ぶかは keymap.js に分けてある。
const commands = {
  "project.save": { run: () => send({ type: "save" }) },
  "edit.undo": { enabled: () => !!project, run: () => send({ type: "undo" }) },
  "edit.redo": { enabled: () => !!project, run: () => send({ type: "redo" }) },
  "project.close": { run: () => send({ type: "home" }) },
  "transport.toggle": { enabled: () => !!project, run: () => send({ type: "togglePlay" }) },
  "transport.metronome": {
    run: () => {
      const on = $("metronome").getAttribute("aria-pressed") !== "true";
      store("metronome", on);
      send({ type: "setMetronome", on });
    },
  },
  "track.add": { run: () => send({ type: "addTrack" }) },
  "note.length": { enabled: () => rollOpen() && !mixerOpen(), run: (digit) => setNoteLength(kLengths[digit - 1].beats) },
  "mixer.toggle": { enabled: () => !!project, run: () => showMixer(!mixerOpen()) },
  "mixer.close": { enabled: () => mixerOpen(), run: () => showMixer(false) },
  "roll.close": { enabled: () => rollOpen() && !mixerOpen(), run: () => closeRoll() },
  "edit.delete": { enabled: () => rollOpen() && !mixerOpen() && selectedNote >= 0, run: () => deleteNote(selectedNote) },
  "settings.close": { enabled: () => !$("settings").hidden, run: () => showSettings(false) },
};

// 実行できたら true
function runCommand(id, value) {
  const command = commands[id];
  if (!command || command.enabled?.() === false) return false;
  command.run(value);
  return true;
}
