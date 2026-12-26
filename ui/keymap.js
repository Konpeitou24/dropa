"use strict";

// キーの割り当てだけを書く。
//   code    : 物理キー(KeyboardEvent.code)
//   ctrl    : Ctrl を押しながら
//   shift   : Shift の有無(書かなければ、どちらでもよい)
//   typing  : 文字の入力中でも効かせる
//   repeat  : 押しっぱなしで繰り返す
const keymap = [
  { code: "KeyS", ctrl: true, command: "project.save", typing: true },
  { code: "KeyZ", ctrl: true, shift: false, command: "edit.undo", repeat: true },
  { code: "KeyZ", ctrl: true, shift: true, command: "edit.redo", repeat: true },
  { code: "KeyY", ctrl: true, command: "edit.redo", repeat: true },
  { code: "Space", command: "transport.toggle" },
  { code: "Home", command: "transport.rewind" },
  { code: "KeyC", ctrl: true, command: "edit.copy" },
  { code: "KeyX", ctrl: true, command: "edit.cut" },
  { code: "KeyV", ctrl: true, command: "edit.paste" },
  { code: "KeyA", ctrl: true, command: "edit.selectAll" },
  { code: "KeyD", ctrl: true, shift: false, command: "edit.duplicate" },
  { code: "KeyD", ctrl: true, shift: true, command: "edit.duplicateBar" },
  { code: "Escape", command: "settings.close", typing: true },
  { code: "Escape", command: "plugins.close", typing: true },
  { code: "Escape", command: "mixer.close" },
  { code: "Escape", command: "region.clear" },
  { code: "Escape", command: "roll.close" },
  { code: "Tab", shift: false, command: "mixer.toggle" },
  { code: "F3", command: "mixer.toggle" },
  { code: "Delete", command: "edit.delete" },
  { code: "Backspace", command: "edit.delete" },
];

document.addEventListener("keydown", (event) => {
  // 同じキーが複数ある時は、今使えるものを選ぶ
  const matches = keymap.filter((b) => b.code === event.code && !!b.ctrl === event.ctrlKey && (b.shift ?? event.shiftKey) === event.shiftKey && !event.altKey);
  const binding = matches.find((b) => commands[b.command].enabled?.() !== false) ?? matches[0];
  if (!binding || (!binding.typing && event.target.tagName === "INPUT")) return;
  const enabled = commands[binding.command].enabled?.() !== false;
  // Ctrl の操作は、実行できない時もブラウザ標準の動きを止める
  if (enabled || binding.ctrl) event.preventDefault();
  if (enabled && (!event.repeat || binding.repeat)) runCommand(binding.command, binding.value);
});
