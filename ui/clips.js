"use strict";

// レーン上の MIDI の枠。位置は拍で持ち、CSS が今表示している小節に合わせて置く。
//   空きをダブルクリック: 1小節の枠を作る / 枠をダブルクリック: ピアノロールを開く
//   枠をドラッグ: 移動 / 右端をドラッグ: 長さを変える(どちらも小節単位)
let selectedClip = null;  // { track, clip }

function selectClip(track, clip) {
  selectedClip = clip === null ? null : { track, clip };
  for (const node of document.querySelectorAll(".clip")) {
    node.classList.toggle("selected", Number(node.dataset.clip) === clip);
  }
}

// クリップ内のノートを小さく見せる
function clipPreview(clip) {
  const pitches = clip.notes.map((n) => n[0]);
  const low = Math.min(...pitches) - 2, high = Math.max(...pitches) + 3;
  const svg = svgElement("svg", { class: "preview", viewBox: `0 0 ${clip.length} ${Math.max(12, high - low)}`, preserveAspectRatio: "none" });
  for (const [pitch, start, length] of clip.notes) {
    if (start < clip.length) {
      svg.append(svgElement("rect", { x: start, y: high - pitch - 1, width: Math.min(length, clip.length - start) * 0.92, height: 1 }));
    }
  }
  return svg;
}

function createClip(track, clip) {
  const node = element("div", "clip");
  node.dataset.clip = clip.id;
  node.style.setProperty("--s", clip.start);
  node.style.setProperty("--l", clip.length);
  node.classList.toggle("selected", selectedClip?.clip === clip.id);
  if (clip.notes.length) node.append(clipPreview(clip));
  const grip = element("i", "grip");
  node.append(grip);

  node.addEventListener("pointerdown", (event) => {
    if (event.button !== 0) return;
    event.stopPropagation();
    selectTrack(track.id);
    selectClip(track.id, clip.id);
    const resizing = event.target === grip;
    const beatWidth = node.getBoundingClientRect().width / clip.length;
    let start = clip.start, length = clip.length;
    drag(node, event, (dx) => {
      const bars = Math.round(dx / beatWidth / 4) * 4;
      if (resizing) length = Math.max(4, clip.length + bars);
      else start = Math.max(0, clip.start + bars);
      node.style.setProperty("--s", start);
      node.style.setProperty("--l", length);
    }, () => {
      if (start !== clip.start || length !== clip.length) {
        send({ type: "editClip", track: track.id, clip: clip.id, start, length });
      }
    });
  });
  node.addEventListener("dblclick", (event) => {
    event.stopPropagation();
    openRoll(track.id, clip.id);
  });
  return node;
}

function createLane(track) {
  const lane = element("div", "lane");
  const clips = element("div", "clips");
  clips.append(...track.clips.map((clip) => createClip(track, clip)));
  lane.append(clips);
  lane.addEventListener("pointerdown", () => selectClip(null, null));
  lane.addEventListener("dblclick", (event) => {
    const box = clips.getBoundingClientRect();
    const beats = $("ruler").childElementCount * 4;
    const first = Number($("ruler").dataset.first ?? 0) * 4;
    const beat = first + ((event.clientX - box.x) / box.width) * beats;
    send({ type: "addClip", track: track.id, start: Math.max(0, Math.floor(beat / 4) * 4), length: 4 });
  });
  return lane;
}
