"use strict";

// 環境の「操作」。割り当ての欄を押してから、使いたいキーを押す(ホイールは修飾キーを押しながら回す)
let waiting = null;  // 入力を待っている操作
const keyButtons = new Map();

function showKeys() {
  for (const [command, button] of keyButtons) {
    const listening = command === waiting;
    button.classList.toggle("waiting", listening);
    const wheel = command.startsWith("wheel.");
    button.textContent = listening ? t(wheel ? "keys.turnWheel" : "keys.press")
      : keysOf(command).map((chord) => chordText(chord) + (wheel ? `+${t("keys.wheel")}` : "")).join(" / ") || t("keys.none");
  }
}

function saveKeys() {
  store("shortcuts", customKeys);
  showKeys();
  showShortcutTitles();
}

// 同じ割り当てを持つ操作があれば、そちらには今までの割り当てを渡す(入れ替え)。替わった行は光らせる
function assignKeys(command, chord) {
  const before = keysOf(command);
  const sameKind = (other) => other.startsWith("wheel.") === command.startsWith("wheel.");
  for (const other of Object.keys(shortcuts)) {
    if (other === command || !sameKind(other) || !keysOf(other).includes(chord)) continue;
    const rest = keysOf(other).filter((c) => c !== chord);
    customKeys[other] = rest.length ? rest : before.filter((c) => c !== chord);
    keyButtons.get(other).parentElement.animate(
      [{ background: "color-mix(in srgb, var(--meter-warn) 45%, transparent)" }, { background: "transparent" }], 900);
  }
  customKeys[command] = [chord];
  waiting = null;
  saveKeys();
}

function stopWaiting() {
  if (!waiting) return;
  waiting = null;
  showKeys();
}

addEventListener("keydown", (event) => {
  if (!waiting) return;
  if ($("settings").hidden) return stopWaiting();
  event.preventDefault();
  event.stopImmediatePropagation();  // 待っている間は、ほかの操作を動かさない
  if (event.code === "Escape") return stopWaiting();
  if (waiting.startsWith("wheel.") || /^(Control|Shift|Alt|Meta)/.test(event.code)) return;
  const chord = keyChord(event);
  if (chord !== "Alt+F4" && chord !== "Alt+Space") assignKeys(waiting, chord);  // Windows の操作は残す
}, true);

addEventListener("wheel", (event) => {
  if (!waiting?.startsWith("wheel.") || $("settings").hidden) return;
  event.preventDefault();
  event.stopImmediatePropagation();
  // 修飾キーなしのホイールは、上下のスクロールに使う
  if (wheelChord(event)) assignKeys(waiting, wheelChord(event));
}, { capture: true, passive: false });

addEventListener("pointerdown", (event) => {
  if (waiting && event.target !== keyButtons.get(waiting)) stopWaiting();
}, true);

function buildShortcutPage() {
  for (const [group, list] of Object.entries(shortcutGroups)) {
    const rows = $(`keys-${group}`);
    for (const command of Object.keys(list)) {
      const row = element("div", "key-row");
      const button = element("button", "key-chip");
      button.type = "button";
      button.dataset.command = command;
      button.addEventListener("click", () => {
        waiting = waiting === command ? null : command;
        showKeys();
      });
      keyButtons.set(command, button);
      row.append(element("span", null, t(`keys.${command}`)), button);
      rows.append(row);
    }
  }
  $("keys-reset").addEventListener("click", () => {
    customKeys = {};
    waiting = null;
    saveKeys();
  });
  showKeys();
}

buildShortcutPage();
