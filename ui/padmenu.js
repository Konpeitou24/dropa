"use strict";

// ドラムの段の出し入れと名前。
//   +: 「ドラムN」の段がすぐ増える / 名前をダブルクリック: 名前を変える / 右クリック: その段のメニュー
const usedPitches = (track) => new Set([...usedRows(track), ...pads.map((pad) => pad.pitch)]);

// 空いている高さの段を1つ増やす。ファイルがあれば、そのまま読み込む
function addPad(file, track = rollTrack()) {
  if (!track?.drum) return;
  const used = usedPitches(track);
  let pitch = kFirstCustom;
  while (used.has(pitch) && pitch <= kLastCustom) pitch++;
  if (pitch > kLastCustom) return notify("error.padFull", true);
  send({ type: "setRows", id: track.id, rows: [...shownPads(track).map((pad) => pad.pitch), pitch] });
  if (file) loadSample(track.id, pitch, file);
  return pitch;
}

function renamePad(pitch) {
  const track = rollTrack();
  const label = $("keys").querySelector(`.pad[data-pitch="${pitch}"] .pad-name`);
  if (!track || !label) return;
  const before = label.textContent;
  const input = element("input", "name-input");
  input.value = before;
  input.maxLength = 30;
  input.setAttribute("aria-label", t("drum.rename"));
  let done = false;
  const finish = (commit) => {
    if (done) return;
    done = true;
    const name = input.value.trim();
    label.textContent = commit && name ? name : before;
    input.replaceWith(label);
    if (commit && name !== before) send({ type: "renamePad", id: track.id, pitch, name });
  };
  input.addEventListener("pointerdown", (event) => event.stopPropagation());
  input.addEventListener("keydown", (event) => {
    event.stopPropagation();  // 打っている文字を、画面の操作にしない
    if (event.isComposing) return;
    if (event.key === "Enter" || event.key === "Escape") finish(event.key === "Enter");
  });
  input.addEventListener("blur", () => finish(true));
  label.replaceWith(input);
  input.focus();
  input.select();
}

// 並べる内蔵の楽器を選ぶ。音を置いてある段は外せない
function openBuiltinMenu(x, y) {
  const track = rollTrack();
  const used = usedRows(track);
  const shown = pads.map((pad) => pad.pitch);
  openMenu(x, y, kDrumPads.map((pad) => {
    const on = shown.includes(pad.pitch);
    return { label: t(`drum.${pad.key}`), icon: on ? "check" : "none", disabled: on && (used.has(pad.pitch) || shown.length === 1),
      run: () => send({ type: "setRows", id: track.id, rows: on ? shown.filter((p) => p !== pad.pitch) : [...shown, pad.pitch] }) };
  }));
}

function openPadMenu(event) {
  event.preventDefault();
  event.stopPropagation();
  const track = rollTrack();
  const row = event.target.closest(".pad");
  if (!track?.drum) return;
  const { clientX: x, clientY: y } = event;
  if (!row) return openBuiltinMenu(x, y);
  const pitch = Number(row.dataset.pitch);
  const custom = !!drumPad(pitch).custom;
  const own = !!track.pads?.[pitch];
  const hasNotes = track.notes.some((note) => note[0] === pitch);
  openMenu(x, y, [
    { label: t("drum.rename"), icon: "pencil", run: () => renamePad(pitch) },
    { label: t("drum.load"), icon: "folder", run: () => pickSample(pitch) },
    { label: t(custom ? "drum.removeOwn" : "drum.reset"), icon: "cross", disabled: !own,
      run: () => send({ type: "setSample", id: track.id, pitch }) },
    "-",
    { label: t("drum.builtins"), icon: "drum", run: () => openBuiltinMenu(x, y) },
    { label: t("drum.removeRow"), icon: "trash", hint: hasNotes ? t("drum.hasNotes") : "", disabled: hasNotes || pads.length === 1,
      run: () => send({ type: "removePad", id: track.id, pitch, rows: pads.map((pad) => pad.pitch).filter((p) => p !== pitch) }) },
  ]);
}

$("keys").addEventListener("contextmenu", openPadMenu);
$("keys").addEventListener("dblclick", (event) => {
  const name = event.target.closest(".pad-name");
  if (name) renamePad(Number(name.closest(".pad").dataset.pitch));
});
