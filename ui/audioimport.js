"use strict";

// 曲のファイル(音声でも、動画の音でも)をタイムラインに落とすと、音声のトラックに置く。
// 置く場所は落とした小節。読み終えるまでは、仮の行に進み具合を出す
{
  const kMaxSeconds = 1800;  // C++ と同じ
  const kChunk = 1 << 20;   // 一度に渡す値の数
  const arrange = $("arrange");
  const carrying = (event) => !!project && !!event.dataTransfer?.types.includes("Files");
  let mark = null;

  // 落とす先: 音声トラックの上ならそのトラック、ほかは新しいトラック。横の位置は小節の頭
  function target(event) {
    const row = event.target.closest?.(".track:not(.leaving)");
    const track = row && trackOf(Number(row.dataset.id))?.audio ? Number(row.dataset.id) : 0;
    const area = (track ? row : $("tracks")).querySelector(".lane .area") ?? $("master-track").querySelector(".lane");
    const box = area.getBoundingClientRect();
    const beat = event.clientX > box.x ? barStart(beatOn(area, event.clientX)) : 0;
    return { track, beat: Math.max(0, beat), row: track ? row : null, box };
  }

  // 置かれる所を、点線の箱で見せる
  function showMark(at) {
    mark ??= document.body.appendChild(element("div", "drop-mark"));
    const first = Number(arrange.style.getPropertyValue("--first")), count = Number(arrange.style.getPropertyValue("--count"));
    const x = at.box.x + Math.min(0.95, Math.max(0, (at.beat - first) / count)) * at.box.width;
    const list = $("tracks").getBoundingClientRect();
    const last = [...$("tracks").children].at(-1)?.getBoundingClientRect();
    const row = at.row?.getBoundingClientRect();
    const height = row?.height ?? last?.height ?? 40;
    const top = row?.y ?? Math.min(arrange.getBoundingClientRect().bottom - height, last ? last.bottom + 2 : list.y);
    Object.assign(mark.style, { left: `${x}px`, top: `${top}px`, width: `${at.box.right - x}px`, height: `${height}px` });
  }
  const hideMark = () => { mark?.remove(); mark = null; };

  arrange.addEventListener("dragover", (event) => {
    if (!carrying(event)) return;
    event.preventDefault();
    event.stopPropagation();  // ドラムの読み込みより先に受ける
    event.dataTransfer.dropEffect = "copy";
    showMark(target(event));
  });
  arrange.addEventListener("dragleave", (event) => { if (!arrange.contains(event.relatedTarget)) hideMark(); });
  arrange.addEventListener("drop", async (event) => {
    if (!carrying(event)) return;
    event.preventDefault();
    event.stopPropagation();
    const at = target(event);
    hideMark();
    // 1つずつ順に読む。2つ目からは、それぞれ新しいトラックへ
    let track = at.track;
    for (const file of [...event.dataTransfer.files]) {
      await importSong(file, track, at.beat);
      track = 0;
    }
  });

  async function importSong(file, track, beat) {
    const name = file.name.replace(/\.[^.]+$/, "");
    const ghost = element("li", "incoming");
    ghost.append(element("span", "name", name), element("i"));
    $("tracks").append(ghost);
    ghost.scrollIntoView({ block: "nearest" });
    const opened = project.path;
    try {
      const buffer = await new OfflineAudioContext(2, 1, 48000).decodeAudioData(await file.arrayBuffer());
      if (buffer.duration > kMaxSeconds) return notify("error.audioLong", true);
      const channels = Math.min(2, buffer.numberOfChannels);
      const sources = Array.from({ length: channels }, (_, c) => buffer.getChannelData(c));
      const total = buffer.length * channels;
      // 長い曲の写しを丸ごと持たないように、渡す分だけを左右交互に並べる
      for (let offset = 0; offset < total; offset += kChunk) {
        if (project?.path !== opened) return;  // 曲を閉じた
        const part = new Float32Array(Math.min(kChunk, total - offset));
        for (let i = 0; i < part.length; i++) part[i] = sources[(offset + i) % channels][Math.floor((offset + i) / channels)];
        send({ type: "importAudio", track, beat, name, rate: buffer.sampleRate, channels, total, offset,
          pcm: base64Of(new Uint8Array(part.buffer)) });
        ghost.style.setProperty("--done", Math.min(1, (offset + part.length) / total));
        await new Promise((next) => setTimeout(next));  // 進み具合を描く間
      }
    } catch {
      notify("error.song", true);
    } finally {
      ghost.remove();
    }
  }
}

// 曲が入った音声トラックは、音源ボタンの隣に BPM 合わせを出す。押した時に1回だけ合わせ、合ったら数字が跳ねる
let tempoAsked = null;  // 押した時の BPM
function showTempoButton(switches, track) {
  let button = switches.querySelector(".tempo-sync");
  if (!(track.audio && track.clips?.length)) return button?.remove();
  if (!button) {
    button = element("button", "tempo-sync");
    button.type = "button";
    button.title = t("track.tempo");
    button.setAttribute("aria-label", button.title);
    button.append(element("span", "", "BPM"));
    button.addEventListener("click", () => {
      tempoAsked = project.bpm;
      setTimeout(() => { tempoAsked = null; }, 3000);
      send({ type: "syncTempo", id: switches.track });
    });
    switches.append(button);
  }
  if (tempoAsked === null || tempoAsked === project.bpm) return;
  tempoAsked = null;
  $("bpm").animate([{ transform: "scale(1.35)", color: "var(--accent)" }, { transform: "none" }], 380);
}

// 曲のキー。1回押すと調べて出し、もう1回押すと次の候補に替える。
// 打ち込んだ音が無い間は、移調の段も同じキーにする(書いた音の高さは変えない)
const songKeys = new Map();  // トラックの番号 → { keys: [[長調の主音, 短調か]], at }
const keyLabel = ([major, minor]) => (minor ? kMinorNames : kTonicNames)[major];

function showKeyButton(head, track) {
  let button = head.querySelector(".key-detect");
  if (!(track.audio && track.clips?.length)) return button?.remove();
  if (!button) {
    button = element("button", "key-detect");
    button.type = "button";
    button.title = t("track.key");
    button.setAttribute("aria-label", button.title);
    button.addEventListener("click", (event) => {
      event.stopPropagation();
      const found = songKeys.get(track.id);
      if (!found) return send({ type: "detectKey", id: track.id });
      found.at = (found.at + 1) % found.keys.length;
      useSongKey(track.id);
    });
    head.append(button);
  }
  const found = songKeys.get(track.id);
  button.textContent = found ? keyLabel(found.keys[found.at]) : "キー";
}

function receiveSongKey(id, keys) {
  songKeys.set(id, { keys, at: 0 });
  useSongKey(id);
}

function useSongKey(id) {
  const found = songKeys.get(id), button = document.querySelector(`.track[data-id="${id}"] .key-detect`);
  if (!found) return;
  if (button) {
    button.textContent = keyLabel(found.keys[found.at]);
    button.animate([{ transform: "scale(1.35)" }, { transform: "none" }], 260);
  }
  const written = project.tracks.some((other) => !other.drum && !other.audio && other.notes?.length);
  if (written || shiftList().some(([beat]) => beat > 0)) return;
  const semi = found.keys[found.at][0];
  commitShift(withShift(shiftList(), 0, semi > 6 ? semi - 12 : semi));
}
