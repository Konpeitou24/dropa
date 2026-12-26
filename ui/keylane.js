"use strict";

// 移調の行。小節を押したまま上下に引くと半音ずつ、押して離すとキーを一覧から選べる。
// ホイールでその区間を半音ずつ、境目は横に引いて動かし、右クリックで切り替わりを消す
const shiftLabel = (semi) => (semi > 0 ? `+${semi}` : `${semi}`);

function renderKeyLane() {
  const area = $("key-area");
  if (!project) return area.replaceChildren();
  const list = shiftList();
  const starts = [[0, shiftAt(0, list)], ...list.filter(([at]) => at > 0)];
  const old = [...area.children];
  starts.forEach(([at, semi], i) => {
    let span = old[i];
    if (!span) {
      span = element("div", "key-span");
      span.append(element("i", "key-edge"), element("b"), element("small"));
      area.append(span);
    }
    span.dataset.at = at;
    span.style.setProperty("--s", at);
    span.style.setProperty("--e", starts[i + 1]?.[0] ?? 100000);
    span.classList.toggle("moved", semi !== 0);
    span.querySelector("b").textContent = kTonicNames[mod12(semi)];
    span.querySelector("small").textContent = semi ? shiftLabel(semi) : "";
    span.querySelector(".key-edge").hidden = !i;
  });
  for (const span of old.slice(starts.length)) span.remove();
}

function laneBar(x) {
  const rect = $("key-area").getBoundingClientRect(), count = barsInView() * 4;
  const first = Number($("ruler").dataset.first ?? 0) * 4;
  return barStart(first + (Math.min(rect.width - 1, Math.max(0, x - rect.x)) / rect.width) * count);
}
const sectionStart = (beat) => shiftList().reduce((start, [at]) => (at <= beat ? at : start), 0);
const hearKey = (semi) => { if (previewOn) playTone(60 + semi); };

function pressKeyLane(event) {
  if (!project || event.button !== 0) return;
  event.preventDefault();
  closeKeyPop();
  const base = [...(project.transpose ?? [])];
  const x = event.clientX, lane = $("key-lane");
  if (event.target.classList.contains("key-edge")) {  // 境目を動かす
    const at = Number(event.target.parentElement.dataset.at), value = shiftAt(at, base);
    const rest = base.filter(([beat]) => beat !== at);
    drag(lane, event, (dx) => {
      shiftDraft = withShift(rest, laneBar(x + dx), value);
      showShift();
    }, () => commitShift(shiftList()));
    return;
  }
  const bar = laneBar(x), from = shiftAt(bar, base);
  let value = from, turned = false;
  drag(lane, event, (dx, dy) => {
    const next = Math.max(-kMaxShift, Math.min(kMaxShift, from - Math.round(dy / 12)));
    turned ||= next !== from;
    if (next === value) return;
    value = next;
    shiftDraft = withShift(base, bar, value);
    hearKey(value);
    showShift();
  }, (moved) => {
    if (turned) commitShift(shiftList());
    else if (!moved) openKeyPop(event.clientX, bar);
  });
}

// ---- キーの一覧。C を打った感覚のまま、選んだキーで鳴る ----
function closeKeyPop() {
  $("key-pop").hidden = true;
}

function openKeyPop(x, bar) {
  const pop = $("key-pop"), now = shiftAt(bar);
  pop.replaceChildren(...kTonicNames.map((name, i) => {
    const semi = i > 6 ? i - 12 : i;  // 近い方向へずらす
    const button = element("button", mod12(now) === i ? "now" : "");
    button.type = "button";
    button.append(element("b", "", name), element("small", "", semi ? shiftLabel(semi) : "±0"));
    button.addEventListener("click", () => {
      closeKeyPop();
      hearKey(semi);
      commitShift(withShift(project.transpose ?? [], bar, semi));
    });
    return button;
  }));
  pop.hidden = false;
  const lane = $("key-lane").getBoundingClientRect();
  pop.style.left = `${Math.max(4, Math.min(window.innerWidth - pop.offsetWidth - 4, x - pop.offsetWidth / 2))}px`;
  pop.style.top = `${lane.bottom + 4}px`;
  animate(pop, [{ opacity: 0, translate: "0 -0.4rem" }, { opacity: 1, translate: "0 0" }], 140);
}

$("key-lane").addEventListener("pointerdown", pressKeyLane);
$("key-lane").addEventListener("wheel", (event) => {
  if (!project || !event.deltaY) return;
  event.preventDefault();
  const at = sectionStart(laneBar(event.clientX));
  const value = Math.max(-kMaxShift, Math.min(kMaxShift, shiftAt(at) - Math.sign(event.deltaY)));
  if (value === shiftAt(at)) return;
  hearKey(value);
  commitShift(withShift(project.transpose ?? [], at, value));
}, { passive: false });
$("key-lane").addEventListener("contextmenu", (event) => {
  event.preventDefault();
  if (!project) return;
  closeKeyPop();
  const at = sectionStart(laneBar(event.clientX));
  const list = project.transpose ?? [];
  commitShift(at ? withShift(list, at, shiftAt(at - 4, list)) : withShift(list, 0, 0));
});
document.addEventListener("pointerdown", (event) => { if (!event.target.closest("#key-pop")) closeKeyPop(); }, true);
document.addEventListener("keydown", (event) => { if (event.key === "Escape") closeKeyPop(); });
renderKeyLane();
