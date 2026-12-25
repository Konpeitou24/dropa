"use strict";

// キーの割り当てだけを書く。
//   code    : 物理キー(KeyboardEvent.code)
//   ctrl    : Ctrl を押しながら
//   typing  : 文字の入力中でも効かせる
//   repeat  : 押しっぱなしで繰り返す
const keymap = [
  { code: "KeyS", ctrl: true, command: "project.save", typing: true },
  { code: "Space", command: "transport.toggle" },
  { code: "Escape", command: "settings.close", typing: true },
];

document.addEventListener("keydown", (event) => {
  const binding = keymap.find((b) => b.code === event.code && !!b.ctrl === event.ctrlKey && !event.altKey);
  if (!binding || (!binding.typing && event.target.tagName === "INPUT")) return;
  const enabled = commands[binding.command].enabled?.() !== false;
  // Ctrl の操作は、実行できない時もブラウザ標準の動きを止める
  if (enabled || binding.ctrl) event.preventDefault();
  if (enabled && (!event.repeat || binding.repeat)) runCommand(binding.command);
});
