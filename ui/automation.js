"use strict";

// 音量のオートメーション。線を引くトラックの編集と、他のトラックの出力先の切り替え。
//   空いた所を押す: 点を足して、そのまま引ける / 点を引く: 動かす(Ctrl で吸い付きなし) / 点を右クリックかダブルクリック: 消す
const kSnap = 0.25;  // 拍
const isAutomation = (id) => !!trackOf(id)?.automation;

// 高さは音量のつまみと同じ目盛り。まん中より少し上が 0dB
const heightOf = (gain) => (1 - fromGain(gain)) * 100;

function paintAutomation(box, points) {
  const shown = points.length ? points : [[0, 1]];
  const span = Math.ceil(shown[shown.length - 1][0] / 1000 + 1) * 1000;  // 最後の点より先まで、線を伸ばす
  box.style.setProperty("--span", span);
  const line = [[0, shown[0][1]], ...shown, [span, shown[shown.length - 1][1]]]
    .map(([beat, gain], i) => `${i ? "L" : "M"}${beat} ${heightOf(gain)}`).join("");
  box.querySelector(".auto-line").setAttribute("d", line);
  box.querySelector(".auto-fill").setAttribute("d", `${line}L${span} 100L0 100Z`);
  box.querySelector("svg").setAttribute("viewBox", `0 0 ${span} 100`);
  box.classList.toggle("flat", !points.length);
  const dots = [...box.querySelectorAll(".auto-point")];
  while (dots.length > points.length) dots.pop().remove();
  points.forEach(([beat, gain], i) => {
    const dot = dots[i] ?? box.appendChild(element("i", "auto-point"));
    dot.style.setProperty("--s", beat);
    dot.style.setProperty("--y", heightOf(gain) / 100);
    dot.dataset.at = i;
  });
}

function buildAutomation(area, trackId) {
  const box = element("div", "automation");
  const picture = svgElement("svg", { preserveAspectRatio: "none" });
  picture.append(svgElement("path", { class: "auto-fill" }), svgElement("path", { class: "auto-line" }));
  box.append(picture, element("output", "auto-value"));
  box.addEventListener("pointerdown", (event) => pressAutomation(event, box, trackId));
  box.addEventListener("dblclick", (event) => removePoint(box, trackId, event));
  box.addEventListener("contextmenu", (event) => {
    event.preventDefault();
    removePoint(box, trackId, event);
  });
  area.append(box);
  return box;
}

// トラックの行の中身を、種類に合わせる
function syncAutomation(lane, track) {
  const area = lane.firstElementChild;
  let box = area.querySelector(".automation");
  if (!track.automation) return box?.remove();
  box ??= buildAutomation(area, track.id);
  if (!box.classList.contains("dragging")) paintAutomation(box, track.points ?? []);
}

function sendPoints(trackId, points, commit) {
  send({ type: "setAutomation", id: trackId, points, commit });
}

function removePoint(box, trackId, event) {
  const dot = event.target.closest(".auto-point"), track = trackOf(trackId);
  if (!dot || !track) return;
  track.points = track.points.filter((_, i) => i !== Number(dot.dataset.at));
  paintAutomation(box, track.points);
  sendPoints(trackId, track.points, true);
}

function pressAutomation(event, box, trackId) {
  event.stopPropagation();  // 行の範囲選びは始めない
  const track = trackOf(trackId);
  if (!track) return;
  selectTrack(trackId);
  if (event.button !== 0) return;
  const rect = box.getBoundingClientRect();
  const beatAt = (x, free) => {
    const beat = Number($("ruler").dataset.first ?? 0) * 4 + ((x - rect.x) / rect.width) * barsInView() * 4;
    return Math.max(0, free ? beat : Math.round(beat / kSnap) * kSnap);
  };
  const gainAt = (y) => {
    const gain = toGain(Math.min(1, Math.max(0, 1 - (y - rect.y) / rect.height)));
    return Math.abs(gain - 1) < 0.06 ? 1 : Number(gain.toFixed(4));  // 0dB には軽く吸い付く
  };
  const dot = event.target.closest(".auto-point");
  const at = dot ? Number(dot.dataset.at) : -1;
  const held = dot ? track.points[at] : [beatAt(event.clientX, event.ctrlKey), gainAt(event.clientY)];
  const others = (track.points ?? []).filter((_, i) => i !== at);
  const grip = dot ? beatAt(event.clientX, true) - held[0] : 0;  // 掴んだ所と点のずれ
  let moving = held, points;
  const show = () => {
    points = [...others, moving].sort((a, b) => a[0] - b[0]);
    paintAutomation(box, points);
    const label = box.querySelector(".auto-value");
    label.textContent = `${gainText(moving[1])} dB`;
    label.style.setProperty("--s", moving[0]);
    label.style.setProperty("--y", heightOf(moving[1]) / 100);
    label.classList.toggle("below", heightOf(moving[1]) < 40);
  };
  show();
  box.classList.add("dragging");
  const x = event.clientX, y = event.clientY;
  drag(box, event, (dx, dy, e) => {
    const beat = beatAt(x + dx, true) - grip;
    moving = [Math.max(0, e.ctrlKey ? beat : Math.round(beat / kSnap) * kSnap), gainAt(y + dy)];
    show();
    sendPoints(trackId, points, false);
  }, (moved) => {
    box.classList.remove("dragging");
    if (dot && !moved) return;  // 点を押しただけ
    track.points = points;
    sendPoints(trackId, points, true);
  });
}

// 出力先のボタン。オートメーショントラックがある時だけ出す
function outputSwitch(trackId) {
  const button = iconButton("output", "output", "track.output", () => {
    const track = trackOf(trackId);
    if (!track) return;
    const choose = (target) => () => send({ type: "setOutput", id: trackId, target });
    const rect = button.getBoundingClientRect();
    openMenu(rect.left, rect.bottom + 2, [
      { label: t("mixer.master"), icon: track.output ? "output" : "check", run: choose(0) },
      ...project.tracks.filter((other) => other.automation)
        .map((other) => ({ label: trackName(other), icon: track.output === other.id ? "check" : "automation", run: choose(other.id) })),
    ]);
  });
  button.type = "button";
  return button;
}

function showOutput(button, track) {
  const targets = project.tracks.filter((other) => other.automation);
  const target = targets.find((other) => other.id === track.output);
  button.hidden = track.automation || !targets.length;
  button.classList.toggle("routed", !!target);
  if (target) button.dataset.color = (target.id - 1) % 6;
  else delete button.dataset.color;
  button.title = `${t("track.output")}: ${target ? trackName(target) : t("mixer.master")}`;
  button.setAttribute("aria-label", button.title);
}
