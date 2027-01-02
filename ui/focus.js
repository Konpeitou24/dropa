"use strict";

// フォーカス: タイムラインで選んだ範囲(小節単位)のノートを、下のピアノロールに出す。区画は作らない。
//   押す: その1小節 / 横に引く: 範囲を広げる
let focus = null;  // { track, from, to }  from と to は拍

const barStart = (beat) => Math.max(0, Math.floor(beat / 4) * 4);

function setFocus(track, from, to) {
  focus = { track, from, to };
  showFocus();
}

function clearFocus() {
  focus = null;
  showFocus();
}

// レーン上の選択範囲。部品は残したまま、位置と幅を滑らかに変える
function placeFocus(box, trackId) {
  const on = focus?.track === trackId;
  if (on) {
    const apply = () => {
      box.style.setProperty("--s", focus.from);
      box.style.setProperty("--l", focus.to - focus.from);
    };
    if (box.classList.contains("on")) apply();
    else jump(box, apply);
  }
  box.classList.toggle("on", on);
}

// 別のトラックを選んだ時は、幅を保ったまま移る。bar が今の範囲の外なら、そこから始める
function moveFocus(track, bar = focus.from) {
  if (isAutomation(track)) return;
  const from = bar >= focus.from && bar < focus.to ? focus.from : bar;
  setFocus(track, from, from + focus.to - focus.from);
  openRoll();
}

function showFocus() {
  for (const item of $("tracks").children) placeFocus(item.querySelector(".focus"), Number(item.dataset.id));
}

// ノートの小さな表示。高さはそのトラックで使っている音域に合わせる
function updateLane(lane, track) {
  const area = lane.firstElementChild;
  const pitches = track.notes.map((n) => n[0]);
  const high = Math.max(...pitches) + 2, range = Math.max(12, high - Math.min(...pitches) + 2);
  const old = [...area.querySelectorAll(".mini:not(.leaving)")];
  const { pairs, rest } = pairNodes(old, track.notes);
  track.notes.forEach((value, i) => {
    let mini = pairs[i];
    const apply = () => {
      mini.style.setProperty("--s", value[1]);
      mini.style.setProperty("--l", value[2]);
      mini.style.top = `${((high - value[0]) / range) * 100}%`;
    };
    if (mini) apply();
    else {
      mini = element("i", "mini");
      area.append(mini);
      jump(mini, apply);
      animate(mini, [{ opacity: 0, transform: "scaleX(0.2)" }, { opacity: 1, transform: "none" }], 200);
    }
    mini.value = value;
  });
  for (const mini of rest) leave(mini, [{ opacity: 1 }, { opacity: 0 }]);
}

// 幅を保ったまま、bar の小節が入るところまで動かす
function reachFocus(bar) {
  if (bar >= focus.from && bar < focus.to) return;
  const width = focus.to - focus.from;
  const from = Math.max(0, bar < focus.from ? bar : bar + 4 - width);
  setFocus(focus.track, from, from + width);
  openRoll();
}

// 選んだ範囲の左右の端。掴める所なら "from" か "to"
function focusEdge(area, trackId, x) {
  if (focus?.track !== trackId || !rollOpen()) return null;
  const box = area.querySelector(".focus").getBoundingClientRect();
  if (Math.abs(x - box.right) <= 6) return "to";
  return Math.abs(x - box.x) <= 6 ? "from" : null;
}

// 端を引くと、小節ずつ広がる・縮む
function widenFocus(event, lane, area, edge) {
  event.preventDefault();
  clearRegion();
  const x = event.clientX;
  drag(lane, event, (dx) => {
    const bar = Math.max(0, Math.round(beatOn(area, x + dx) / 4) * 4);
    const from = edge === "from" ? Math.min(bar, focus.to - 4) : focus.from;
    const to = edge === "to" ? Math.max(bar, focus.from + 4) : focus.to;
    if (from === focus.from && to === focus.to) return;
    setFocus(focus.track, from, to);
    openRoll();
  }, () => {});
}

// レーンの横の位置が指す拍
function beatOn(area, x) {
  const rect = area.getBoundingClientRect();
  const first = Number($("ruler").dataset.first ?? 0) * 4;
  return first + (Math.min(rect.width - 1, Math.max(0, x - rect.x)) / rect.width) * barsInView() * 4;
}

function createLane(track) {
  const lane = element("div", "lane");
  const area = element("div", "area");
  const box = element("div", "focus");
  area.append(element("canvas", "track-wave"), box, element("div", "region"));
  lane.append(area);
  placeFocus(box, track.id);
  updateLane(lane, track);
  syncAutomation(lane, track);

  lane.addEventListener("pointerdown", (event) => {
    if (isAutomation(track.id)) return;  // 線の編集は automation.js
    if (event.button === 2 && trackOf(track.id)?.audio) {  // 録音は、フォーカスした所に操作を出す
      const bar = barStart(beatOn(area, event.clientX));
      if (focus?.track !== track.id || bar < focus.from || bar >= focus.to) setFocus(track.id, bar, bar + 4);
      openRoll();
      return audioMenu(event);
    }
    if (event.button === 2) return lanePress(event, lane, track.id);
    if (event.button !== 0) return;
    const edge = focusEdge(area, track.id, event.clientX);
    if (edge) return widenFocus(event, lane, area, edge);
    const press = () => {
      clearRegion();
      const beatAt = (x) => beatOn(area, x);
      const anchor = barStart(beatAt(event.clientX));
      let picking = !(rollOpen() && focus && focus.track !== track.id);  // 別のトラックは、引くまで幅を保つ
      const pick = (x) => {
        const bar = barStart(beatAt(x));
        const from = Math.min(anchor, bar), to = Math.max(anchor, bar) + 4;
        if (focus?.track === track.id && focus.from === from && focus.to === to && rollOpen()) return;
        setFocus(track.id, from, to);
        openRoll();  // 引いている間も、下の表示がついてくる
      };
      // 同じトラックの範囲の外は、押しただけなら幅を保って移る(引けば選び直し)
      const outside = picking && rollOpen() && focus?.track === track.id && (anchor < focus.from || anchor >= focus.to);
      if (outside) { picking = false; reachFocus(anchor); }
      else if (picking) pick(event.clientX);
      else moveFocus(track.id, anchor);
      const x = event.clientX;
      drag(lane, event, (dx) => {
        picking ||= barStart(beatAt(x + dx)) !== anchor;
        if (picking) pick(x + dx);
      }, () => {});
    };
    // 選んだ範囲の中は、引くと音ごと運ぶ。押しただけなら、いつもどおり
    if (!inRegion(track.id, beatOn(area, event.clientX))) return press();
    carryRegion(event, lane, () => {
      clearRegion();
      const bar = barStart(beatOn(area, event.clientX));
      if (rollOpen() && focus && focus.track !== track.id) moveFocus(track.id, bar);
      else { setFocus(track.id, bar, bar + 4); openRoll(); }
    });
  });
  lane.addEventListener("pointermove", (event) => {
    if (event.buttons) return;
    if (isAutomation(track.id)) return void (lane.style.cursor = "");
    lane.style.cursor = focusEdge(area, track.id, event.clientX) ? "ew-resize" : inRegion(track.id, beatOn(area, event.clientX)) ? "grab" : "";
  });
  return lane;
}
