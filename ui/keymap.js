"use strict";

// キーとホイールの割り当て。変更は環境の「操作」で(shortcutpage.js)。
// 割り当ては "Ctrl+Shift+KeyD" のような文字列(後ろは KeyboardEvent.code)。ホイールは修飾キーだけ
//   typing : 文字の入力中でも効かせる / repeat : 押しっぱなしで繰り返す
const shortcutGroups = {
  play: {
    "transport.toggle": { keys: ["Space"] },
    "transport.record": { keys: ["KeyR"] },
    "transport.rewind": { keys: ["Home"] },
    "project.save": { keys: ["Ctrl+KeyS"], typing: true },
  },
  edit: {
    "edit.undo": { keys: ["Ctrl+KeyZ"], repeat: true },
    "edit.redo": { keys: ["Ctrl+Shift+KeyZ", "Ctrl+KeyY"], repeat: true },
    "edit.copy": { keys: ["Ctrl+KeyC"] },
    "edit.cut": { keys: ["Ctrl+KeyX"] },
    "edit.paste": { keys: ["Ctrl+KeyV"] },
    "edit.selectAll": { keys: ["Ctrl+KeyA"] },
    "edit.duplicate": { keys: ["Ctrl+KeyD"] },
    "edit.duplicateBar": { keys: ["Ctrl+Shift+KeyD"] },
    "edit.delete": { keys: ["Delete", "Backspace"] },
    "velocity.hold": { keys: ["KeyV"] },  // 押している間
  },
  view: {
    "page.next": { keys: ["Tab"] },
    "mixer.toggle": { keys: ["F3"] },
  },
  wheel: {
    "wheel.scrollX": { keys: ["Shift"] },
    "wheel.zoomY": { keys: ["Ctrl"] },
    "wheel.zoomX": { keys: ["Ctrl+Shift"] },
  },
};
const shortcuts = Object.assign({}, ...Object.values(shortcutGroups));
// Esc は「閉じる・やめる」に固定(割り当てを変える時の取り消しにも使う)
const escapeCommands = ["env.close", "mixer.close", "sources.close", "region.clear", "selection.clear", "roll.close"];

let customKeys = load("shortcuts", {});
const keysOf = (command) => customKeys[command] ?? shortcuts[command].keys;

const modifiers = (event) => [event.ctrlKey && "Ctrl", event.altKey && "Alt", event.shiftKey && "Shift"].filter(Boolean);
const keyChord = (event) => [...modifiers(event), event.code].join("+");
const wheelChord = (event) => modifiers(event).join("+");

const kKeyNames = { ArrowLeft: "←", ArrowRight: "→", ArrowUp: "↑", ArrowDown: "↓", Backspace: "BackSpace", Escape: "Esc" };
// 記号キーは、お使いのキーボードの刻印で見せる
let keyLayout = null;
navigator.keyboard?.getLayoutMap?.().then((map) => {
  keyLayout = map;
  showShortcutTitles();
  if (typeof showKeys === "function") showKeys();
}).catch(() => {});

function chordText(chord) {
  return chord.split("+").map((part) => kKeyNames[part] ?? keyLayout?.get(part)?.toUpperCase() ?? part.replace(/^(Key|Digit)/, "").replace(/^Numpad/, "テンキー")).join("+");
}
const shortcutText = (command) => (keysOf(command)[0] ? chordText(keysOf(command)[0]) : t("keys.none"));

const wheelAction = (chord) => Object.keys(shortcutGroups.wheel).find((action) => keysOf(action).includes(chord));

// 説明の吹き出しに添えるキー(data-keys)を、今の割り当てに合わせる。説明の文にはキーを書かない
function showShortcutTitles() {
  $("play").title = t(document.body.classList.contains("playing") ? "transport.stop" : "transport.play");
  const show = (node, ...commands) => {
    node.dataset.keys = commands.filter((id) => keysOf(id).length).map(shortcutText).join(" ");
  };
  show($("play"), "transport.toggle");
  $("record").title = t(document.body.classList.contains("recording") ? "transport.recordStop" : "transport.record");
  show($("record"), "transport.record");
  const edit = document.querySelector('[data-page="edit"]'), mixer = document.querySelector('[data-page="mixer"]');
  edit.title = t("page.edit.tip");
  mixer.title = t("page.mixer.tip");
  show(edit, "page.next");
  show(mixer, "page.next", "mixer.toggle");
  $("roll-close").dataset.keys = chordText("Escape");
}

function commandsFor(chord) {
  const bound = chord === "Escape" ? escapeCommands
    : Object.keys(shortcuts).filter((id) => !id.startsWith("wheel.") && keysOf(id).includes(chord));
  // Shift を足しただけの押し方は、割り当てが無ければ同じ操作にする(Tab は別の意味があるので除く)
  if (!bound.length && chord.includes("Shift+") && !chord.endsWith("Tab")) return commandsFor(chord.replace("Shift+", ""));
  return bound;
}

document.addEventListener("keydown", (event) => {
  // 同じキーが複数ある時は、今使えるものを選ぶ
  const matches = commandsFor(keyChord(event));
  const id = matches.find((command) => commands[command].enabled?.() !== false) ?? matches[0];
  if (!id) return;
  const typing = id === "env.close" || shortcuts[id]?.typing;
  if (!typing && event.target.tagName === "INPUT") return;
  const enabled = commands[id].enabled?.() !== false;
  // Ctrl や Alt の操作は、実行できない時もブラウザ標準の動きを止める
  if (enabled || event.ctrlKey || event.altKey) event.preventDefault();
  if (enabled && (!event.repeat || shortcuts[id]?.repeat)) runCommand(id);
});
// Alt を離した時に、ウィンドウのメニューへ移らないようにする
document.addEventListener("keyup", (event) => { if (event.key === "Alt") event.preventDefault(); });

showShortcutTitles();
