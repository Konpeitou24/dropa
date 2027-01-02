"use strict";

// ---- 編集画面 ----
// 選択は画面だけの状態なので、曲には保存しない
let selectedTrack = null;

let pickedTracks = new Set();  // まとめて選んだトラック。selectedTrack も含む

function selectTrack(id) {
  selectedTrack = id;
  pickedTracks = new Set([id]);
  showPicked();
}

function showPicked() {
  for (const item of $("tracks").children) item.classList.toggle("selected", pickedTracks.has(Number(item.dataset.id)));
}

// Ctrl は1つずつ足し引き、Shift は選んでいた行からそこまで
function pickTrack(id, range) {
  const ids = project.tracks.map((track) => track.id);
  const from = ids.indexOf(selectedTrack), to = ids.indexOf(id);
  if (range && from >= 0) pickedTracks = new Set(ids.slice(Math.min(from, to), Math.max(from, to) + 1));
  else if (!pickedTracks.delete(id)) {
    pickedTracks.add(id);
    selectedTrack = id;
  } else if (selectedTrack === id) selectedTrack = [...pickedTracks].pop() ?? null;
  showPicked();
}

// 名前の変更中の状態。一覧が描き直されても入力は続けられる
let renaming = null;  // { id, text }
let rebuildingTracks = false;

// 既定の名前は、種類ごとに1つ目が「トラック」、2つ目から「トラック 1」「トラック 2」…
const defaultName = (track) => {
  const after = (track.number || track.id) - 1;
  return t(track.automation ? "track.automation" : track.audio ? "track.audio" : track.drum ? "track.drum" : track.bass808 ? "track.808" : track.guitar ? "track.guitar" : "track.placeholder", after || "").trim();
};
const trackName = (track) => track.name || track.plugin?.name || defaultName(track);

function nameEditor(track) {
  const input = element("input", "name-input");
  input.value = renaming.text;
  input.maxLength = 60;
  input.setAttribute("aria-label", t("track.rename"));
  const finish = (commit) => {
    if (renaming?.id !== track.id) return;
    const name = renaming.text.trim();
    renaming = null;
    input.replaceWith(nameLabel(track, commit && name !== defaultName(track) ? name : track.name));
    if (commit && name !== trackName(track)) send({ type: "renameTrack", id: track.id, name });
  };
  input.addEventListener("input", () => { renaming.text = input.value; });
  input.addEventListener("keydown", (event) => {
    if (event.isComposing) return;  // 日本語変換の確定の Enter は無視する
    if (event.key === "Enter" || event.key === "Escape") {
      event.preventDefault();
      event.stopPropagation();
      finish(event.key === "Enter");
    }
  });
  input.addEventListener("blur", () => { if (!rebuildingTracks) finish(true); });
  return input;
}

function nameLabel(track, name = track.name) {
  const label = element("span", "name", name || defaultName(track));
  label.title = t("track.rename");
  label.addEventListener("dblclick", () => {
    renaming = { id: track.id, text: label.textContent };
    const input = nameEditor({ ...track, name });
    label.replaceWith(input);
    input.focus();
    input.select();
  });
  return label;
}

function createTrackElement(track) {
  const item = element("li", knownIds.has(track.id) ? "track" : "track new");
  if (track.audio) item.classList.add("audio");
  const remove = element("button", "remove");
  remove.title = t("track.remove");
  remove.append(icon("cross"));
  remove.addEventListener("click", () => send({ type: "removeTrack", id: track.id }));
  const peek = element("button", "peek");
  peek.title = t("track.peek");
  peek.setAttribute("aria-pressed", String(peeked().has(track.id)));
  peek.append(icon("peek"));
  peek.addEventListener("click", () => togglePeek(track.id));
  // 左は名前と操作、右は時間軸のレーン(MIDI などを置く場所)
  const head = element("div", "track-head");
  const volume = trackVolume(track.id);
  item.showVolume = volume.show;
  const toggles = ["mute", "solo"].map((key) => {
    const button = element("button", `ms ${key}`, key[0].toUpperCase());
    button.type = "button";
    button.title = t(`mixer.${key}`);
    button.addEventListener("click", () => {
      const now = project.tracks.find((other) => other.id === track.id);
      if (!now) return;
      const { volume, pan, mute, solo } = now;
      send({ type: "setChannel", id: track.id, volume, pan, mute, solo, [key]: !now[key], commit: true });
    });
    return button;
  });
  item.showMix = (now) => {
    const soloing = project.tracks.some((other) => other.solo);
    toggles[0].setAttribute("aria-pressed", String(!!now.mute));
    toggles[1].setAttribute("aria-pressed", String(!!now.solo));
    item.classList.toggle("silent", !!(now.mute || (soloing && !now.solo)));
  };
  item.showMix(track);
  item.dataset.color = (track.id - 1) % 6;
  const sounds = soundSwitch(track.id);
  item.showSound = (now) => showSound(sounds, now);
  item.showSound(track);
  const more = element("button", "more");
  more.type = "button";
  more.title = t("track.more");
  more.append(icon("more"));
  more.addEventListener("click", () => (inspected === track.id ? closeInspector() : openInspector(track.id)));
  const output = outputSwitch(track.id);
  item.showOutput = (now) => { showOutput(output, now); item.classList.toggle("automates", !!now.automation); };
  item.showOutput(track);
  item.showTempo = (now) => { showTempoButton(sounds, now); showKeyButton(head, now); };
  item.showTempo(track);
  head.append(reorderGrip(), renaming?.id === track.id ? nameEditor(track) : nameLabel(track), ...toggles, output, sounds, volume.node, more, peek, remove);
  item.append(head, createLane(track));
  item.dataset.id = track.id;
  item.dataset.name = trackName(track);
  item.classList.toggle("selected", pickedTracks.has(track.id));
  item.addEventListener("pointerdown", (event) => {
    if (!event.target.closest(".ms, .sound-switch, .key-detect") && !remove.contains(event.target) && !peek.contains(event.target) && !output.contains(event.target) && !volume.node.contains(event.target) && !more.contains(event.target)) {
      if ((event.ctrlKey || event.shiftKey) && !event.target.closest(".lane, input")) {
        if (event.button === 0) pickTrack(track.id, event.shiftKey);
        return;
      }
      // まとめて選んだ行を掴んだ時は、選択を保つ(そのまま運べる。動かさず離せば1つに戻る)
      if (pickedTracks.size > 1 && pickedTracks.has(track.id) && !event.target.closest(".lane")) {
        const x = event.clientX, y = event.clientY;
        if (event.button === 0) item.addEventListener("pointerup", (up) => {
          if (Math.hypot(up.clientX - x, up.clientY - y) < 4) selectTrack(track.id);
        }, { once: true });
        return;
      }
      selectTrack(track.id);
      // 名前などを押して選んだ時も、開いている鍵盤は同じ幅でそのトラックへ(レーンは自分で扱う)
      if (event.button === 0 && !event.target.closest(".lane") && rollOpen() && focus && focus.track !== track.id) moveFocus(track.id);
    }
  });
  return item;
}

// 残るトラックの部品はそのまま使う。消えるものは畳んでから取り除く
function renderTracks() {
  const list = $("tracks");
  const old = new Map([...list.querySelectorAll(".track:not(.leaving)")].map((item) => [Number(item.dataset.id), item]));
  rebuildingTracks = true;
  let at = 0;
  for (const track of project.tracks) {
    let item = old.get(track.id);
    old.delete(track.id);
    if (item) {
      updateLane(item.querySelector(".lane"), track);
      item.showVolume(track.volume);
      item.showMix(track);
      item.showSound(track);
      item.showOutput(track);
      item.showTempo(track);
      syncAutomation(item.querySelector(".lane"), track);
      item.classList.toggle("audio", !!track.audio);
      if (item.dataset.name !== trackName(track) && renaming?.id !== track.id) {
        item.dataset.name = trackName(track);
        const label = nameLabel(track);
        item.querySelector(".name, .name-input").replaceWith(label);
        animate(label, [{ opacity: 0 }, { opacity: 1 }], 220);
      }
    } else {
      item = createTrackElement(track);
    }
    while (list.children[at]?.classList.contains("leaving")) at++;
    if (list.children[at] !== item) list.insertBefore(item, list.children[at] ?? null);
    at++;
  }
  for (const [id, item] of old) {
    if (renaming?.id === id) renaming = null;
    leave(item, [{ height: `${item.offsetHeight}px`, opacity: 1, transform: "none" },
      { height: "0px", opacity: 0, transform: "translateX(-1.5rem)", marginTop: "-0.15rem" }], 220);
  }
  rebuildingTracks = false;
  window.sizeTracks?.();
  pickedTracks = new Set([...pickedTracks].filter((id) => project.tracks.some((track) => track.id === id)));  // 消えた行は外す
  window.renderSources?.();
  window.syncInspector?.();
  showFocus();
  window.drawTrackWaves?.();
  window.drawTake?.();
  window.pruneRegion?.();
  window.showPeekButtons?.();
}

function renderState(next) {
  const opened = next && next.path !== project?.path;
  if (opened) {
    selectedTrack = null;
    window.clearRegion?.();
    closeRoll(true);
    bassPanel.open = false;
    window.closeSources?.();
    window.clearTrackWaves?.();
    for (const strip of strips.values()) { removePair(strip); strip.node.remove(); }
    strips.clear();
    renaming = null;
    $("tracks").replaceChildren();
    animate($("editor"), [{ opacity: 0, transform: "translateY(0.6rem)" }, { opacity: 1, transform: "none" }], 260);
    knownIds = new Set(next.tracks.map((t) => t.id));
    store("recent", [{ name: next.name, path: next.path },
      ...load("recent", []).filter((p) => p.path !== next.path)].slice(0, 8));
  }
  if (opened || (!next && project)) resetPages();
  if (!next && project) { $("name").value = ""; renderRecent(); checkName(); }
  project = next;

  document.body.classList.toggle("has-project", !!project);
  $("start").hidden = !!project;
  $("editor").hidden = !project;
  document.title = project ? `${t("app.name")} - ${project.name}` : t("app.name");
  if (!project) { window.offerUpdate?.(); window.drawWave?.(); window.closeSources?.(); closeBassPanel(); return closeRoll(true); }

  $("title").textContent = project.name;
  $("title").title = project.path;
  $("dirty").classList.toggle("on", project.dirty);
  $("dirty").classList.toggle("failed", project.saveFailed);
  $("dirty").title = t(project.saveFailed ? "status.saveFailed" : "status.dirty");
  if (document.activeElement !== $("bpm")) $("bpm").value = project.bpm;

  const added = project.tracks.some((t) => !knownIds.has(t.id));
  renderTracks();
  renderMaster();
  window.renderKeyLane?.();
  knownIds = new Set(project.tracks.map((t) => t.id));
  if (added) $("tracks").scrollTop = $("tracks").scrollHeight;
  renderRoll();
  syncBassPanel();
  renderMixer();
}

function shake(node) {
  node.classList.remove("shake");
  void node.offsetWidth;  // アニメーションをやり直す
  node.classList.add("shake");
}

function showError(where) {
  notify(where === "audio" ? "status.audioFailed" : `error.${where}`, true);
  if (where === "audio") {
    shake($("play"));
    $("play").title = t("status.audioFailed");
  }
  if (where === "create") shake($("create-form"));
  if (where === "newFolder") shake($("folder-form"));
  if (where === "folder" || where === "open") {
    shake($("start"));
    if (folder) send({ type: "browse", path: folder.path });
  }
}

