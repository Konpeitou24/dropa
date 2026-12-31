"use strict";
// ギターの奏法。選んだ音に、半音・全音のチョーキング、戻し、ビブラートを付ける。
// 値(ノートの6番目): 下2ビット 1=半音 2=全音 3=戻し、+4=ビブラート
const bendButtons = () => [...document.querySelectorAll("#tech-tools button")];
const techniqueOn = (value, key) => (key === 4 ? !!(value & 4) : (value & 3) === key);

// 音の上に、弾いた高さの動きを線で描く。1段が半音
function drawBend(node, value) {
  const shown = node.querySelector(":scope > .bend");
  if (!value) return shown?.remove();
  if (shown?.dataset.value === String(value)) return;
  shown?.remove();
  const kind = value & 3, rows = kind === 1 ? 1 : kind ? 2 : 0;
  const height = Math.max(1, rows);
  const at = (semitones) => (height - semitones) * 10 + 5;
  const rest = kind === 3 ? 0 : rows;  // 落ち着く高さ
  let path = !kind ? `M0 ${at(0)}`
    : kind === 3 ? `M0 ${at(rows)} L30 ${at(rows)} C38 ${at(rows)} 40 ${at(0)} 55 ${at(0)}`
    : `M0 ${at(0)} L5 ${at(0)} C10 ${at(rows)} 18 ${at(rows)} 32 ${at(rows)}`;
  if (value & 4) {  // ビブラートは、戻す向きの小さな波
    const way = kind === 1 || kind === 2 ? 1 : -1;
    for (let x = 55; x < 100; x += 9) path += ` Q${x + 2.25} ${at(rest) + 7 * way} ${x + 4.5} ${at(rest)} T${x + 9} ${at(rest)}`;
  } else path += ` L100 ${at(rest)}`;
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("class", "bend");
  svg.setAttribute("viewBox", `0 0 100 ${(height + 1) * 10}`);
  svg.setAttribute("preserveAspectRatio", "none");
  svg.dataset.value = String(value);
  svg.style.setProperty("--rows", height);
  const line = document.createElementNS("http://www.w3.org/2000/svg", "path");
  line.setAttribute("d", path);
  svg.append(line);
  node.append(svg);
}

function showBendTools() {
  const tools = $("tech-tools");
  tools.hidden = !rollOpen() || !rollTrack()?.guitar;
  if (tools.hidden) return;
  const picked = selectedNotes();
  for (const button of bendButtons()) {
    const key = Number(button.dataset.key);
    button.disabled = !picked.length;
    button.setAttribute("aria-pressed", String(picked.length > 0 && picked.every((n) => techniqueOn(n[5], key))));
  }
}

for (const button of bendButtons()) {
  button.addEventListener("click", () => {
    const key = Number(button.dataset.key), picked = selectedNotes();
    const off = picked.every((n) => techniqueOn(n[5], key));
    for (const note of picked) {
      note[5] = key === 4 ? (off ? note[5] & 3 : note[5] | 4) : (note[5] & 4) | (off ? 0 : key);
    }
    renderNotes();
    sendNotes();
    showBendTools();
  });
}
// 選び直しや描き直しに合わせて、ボタンの状態を追う
new MutationObserver(showBendTools).observe($("notes"), { childList: true, subtree: true, attributes: true, attributeFilter: ["class"] });
