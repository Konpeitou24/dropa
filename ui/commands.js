"use strict";

// 「何ができるか」の一覧。ボタンもキー操作も、必ずここを通して実行する。
// どのキーで呼ぶかは keymap.js に分けてある。
const commands = {
  "project.save": { run: () => send({ type: "save" }) },
  "edit.undo": { enabled: () => !!project, run: () => send({ type: "undo" }) },
  "edit.redo": { enabled: () => !!project, run: () => send({ type: "redo" }) },
  "project.close": { run: () => send({ type: "home" }) },
  "transport.rewind": { enabled: () => !!project, run: () => { send({ type: "seek", beat: 0 }); panTimeline(0, 0); } },
  "transport.toggle": { enabled: () => !!project, run: () => send({ type: "togglePlay" }) },
  "transport.metronome": {
    run: () => {
      const on = $("metronome").getAttribute("aria-pressed") !== "true";
      store("metronome", on);
      send({ type: "setMetronome", on });
    },
  },
  "track.add": { run: () => send({ type: "addTrack" }) },
  "mixer.toggle": { enabled: () => !!project, run: () => showMixer(!mixerOpen()) },
  "mixer.close": { enabled: () => mixerOpen(), run: () => showMixer(false) },
  "roll.close": { enabled: () => rollOpen() && !mixerOpen(), run: () => closeRoll() },
  "edit.delete": { enabled: () => !mixerOpen() && hasSelection(), run: () => deleteSelection() },
  "edit.copy": { enabled: () => !mixerOpen() && hasSelection(), run: () => copySelection() },
  "edit.cut": { enabled: () => !mixerOpen() && hasSelection(), run: () => cutSelection() },
  "edit.paste": { enabled: () => !mixerOpen() && rollOpen() && clipboard.length > 0,
    run: () => pasteAt(hoverBeat >= focus.from && hoverBeat < focus.to ? hoverBeat : focus.from) },
  "edit.selectAll": { enabled: () => !mixerOpen() && rollOpen(), run: () => selectAll() },
  "edit.duplicate": { enabled: () => !mixerOpen() && hasSelection(), run: () => duplicate("after") },
  "edit.duplicateBar": { enabled: () => !mixerOpen() && hasSelection(), run: () => duplicate("bar") },
  "settings.close": { enabled: () => !$("settings").hidden, run: () => showSettings(false) },
};

// 実行できたら true
function runCommand(id, value) {
  const command = commands[id];
  if (!command || command.enabled?.() === false) return false;
  // ノートを引いている間は、消す・戻す・閉じるなどで一覧が変わらないようにする
  if (holding && /^(edit\.|roll\.)/.test(id)) return false;
  command.run(value);
  return true;
}
