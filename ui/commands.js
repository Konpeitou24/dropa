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
  "transport.panic": { enabled: () => !!project, run: () => send({ type: "panic" }) },
  "transport.record": { enabled: () => !!project, run: () => startOrStopRecord() },
  "transport.metronome": {
    run: () => {
      const on = $("metronome").getAttribute("aria-pressed") !== "true";
      store("metronome", on);
      send({ type: "setMetronome", on });
    },
  },
  "velocity.hold": { enabled: () => !mixerOpen() && rollOpen(), run: () => setVelocityMode(true) },
  "track.add": { run: () => send({ type: "addTrack" }) },
  "page.next": { enabled: () => !!project || inEnv(), run: () => nextPage() },
  "mixer.toggle": { enabled: () => !!project, run: () => openPage(currentPage === "mixer" ? "edit" : "mixer") },
  "mixer.close": { enabled: () => currentPage === "mixer", run: () => openPage("edit") },
  "env.close": { enabled: () => inEnv(), run: () => openArea("work") },
  "sources.close": { enabled: () => sourcesOpen() && !mixerOpen(), run: () => closeSources() },
  "selection.clear": { enabled: () => !mixerOpen() && rollOpen() && hasSelection(), run: () => clearSelection() },
  "roll.close": { enabled: () => rollOpen() && !mixerOpen(), run: () => closeRoll() },
  // タイムラインに範囲を選んでいる時は範囲に、そうでなければピアノロールのノートに効かせる
  "region.clear": { enabled: () => !mixerOpen() && !!region, run: () => clearRegion() },
  "edit.delete": { enabled: () => !mixerOpen() && (!!audioFocus() || !!region || hasSelection()),
    run: () => (!region && audioFocus() ? eraseAudio() : region ? eraseRegion() : deleteSelection()) },
  "edit.copy": { enabled: () => !mixerOpen() && (!!audioFocus() || !!region || hasSelection()), run: () => (!region && audioFocus() ? copyAudio() : region ? copyRegion() : copySelection()) },
  "edit.cut": { enabled: () => !mixerOpen() && (!!audioFocus() || !!region || hasSelection()), run: () => (!region && audioFocus() ? cutAudio() : region ? cutRegion() : cutSelection()) },
  "edit.paste": { enabled: () => !mixerOpen() && (!region && audioFocus() ? audioCopied : region ? !!laneClipboard : rollOpen() && clipboard.length > 0),
    run: () => (!region && audioFocus() ? pasteAudio() : region ? pasteRegion(region.tracks[0], region.from)
      : pasteAt(transport.beat >= focus.from && transport.beat < focus.to ? transport.beat : focus.from)) },  // 再生位置の線へ
  "edit.selectAll": { enabled: () => !mixerOpen() && rollOpen(), run: () => selectAll() },
  "edit.duplicate": { enabled: () => !mixerOpen() && (!!audioFocus() || !!region || hasSelection()), run: () => (!region && audioFocus() ? duplicateAudio() : region ? duplicateRegion() : duplicate("after")) },
  "edit.duplicateBar": { enabled: () => !mixerOpen() && !region && hasSelection(), run: () => duplicate("bar") },
};

// 実行できたら true
function runCommand(id, value) {
  const command = commands[id];
  if (!command || command.enabled?.() === false) return false;
  // ノートを引いている間は、消す・戻す・閉じるなどで一覧が変わらないようにする
  // 音源の一覧が前に出ている間は、隠れた鍵盤のノートを触らない
  if (holding && /^(edit\.|roll\.)/.test(id)) return false;
  if (inEnv() && /^(edit\.|roll\.|region\.)/.test(id)) return false;  // 再生は「環境」でも使える
  command.run(value);
  return true;
}
