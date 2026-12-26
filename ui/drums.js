"use strict";

// ドラムサンプラー。ピアノロールの段を、鍵盤の代わりに名前の付いたパッドにする。
//   名前を押す: 音を聞く / 音のファイルを段へ落とす(または読み込みボタン): 差し替え / ×: 内蔵の音に戻す
//   パラアウト: まとまりごとのトラックに分ける
// 上の段から順に並べる。words はファイル名から段を当てる手がかり。cymbal は手で止められる段
const kDrumPads = [
  { pitch: 49, key: "crash", cymbal: true, words: /crash|クラッシュ/i },
  { pitch: 51, key: "ride", cymbal: true, words: /ride|ライド/i },
  { pitch: 46, key: "openHat", cymbal: true, words: /open.?h|h.*open|(^|[^a-z])oh([^a-z]|$)|オープン/i },
  { pitch: 44, key: "pedalHat", words: /pedal|foot|(^|[^a-z])ph([^a-z]|$)|ペダル/i },
  { pitch: 42, key: "closedHat", words: /clos|hi.?hat|(^|[^a-z])(ch|hh)([^a-z]|$)|クローズ|ハット/i },
  { pitch: 50, key: "highTom", words: /(hi|high).?tom|tom.?(hi|high|1)/i },
  { pitch: 47, key: "midTom", words: /mid.?tom|tom.?(mid|2)|タム/i },
  { pitch: 45, key: "lowTom", words: /(low|floor).?tom|tom.?(low|floor|3)|floor|フロア/i },
  { pitch: 39, key: "clap", words: /clap|クラップ/i },
  { pitch: 37, key: "rim", words: /rim|side.?stick|リム/i },
  { pitch: 38, key: "snare", words: /snare|(^|[^a-z])sd?([^a-z]|$)|スネア/i },
  { pitch: 36, key: "kick", words: /kick|bass.?drum|(^|[^a-z])(bd|kd)([^a-z]|$)|キック|バスドラ/i },
];
const kDrumGroups = [["kick", [36]], ["snare", [38, 37]], ["clap", [39]], ["hat", [42, 44, 46]],
  ["tom", [45, 47, 50]], ["crash", [49]], ["ride", [51]]];
const kMaxSampleSeconds = 30;

const drumPad = (pitch) => kDrumPads.find((pad) => pad.pitch === pitch);
// ファイル名から段を当てる。具体的な名前(open hat など)を先に見る
const guessPad = (name) => [36, 38, 46, 44, 42, 37, 39, 45, 50, 47, 49, 51]
  .map(drumPad).find((pad) => pad.words.test(name.replace(/\.[^.]*$/, "").replace(/_/g, " ")));

// ---- パッドの列 ----
function buildPads(track) {
  $("keys").replaceChildren(...kDrumPads.map((pad) => {
    const row = element("div", "pad");
    row.dataset.pitch = pad.pitch;
    const own = track.pads?.[pad.pitch];
    row.classList.toggle("own", !!own);
    const name = element("span", "pad-name", t(`drum.${pad.key}`));
    row.title = own ? own[1] : t("drum.builtin");
    const loadButton = element("button", "pad-load");
    loadButton.title = t("drum.load");
    loadButton.append(icon("folder"));
    loadButton.addEventListener("click", () => pickSample(pad.pitch));
    row.append(name, loadButton);
    if (own) {
      const reset = element("button", "pad-reset");
      reset.title = t("drum.reset");
      reset.append(icon("cross"));
      reset.addEventListener("click", () => send({ type: "setSample", id: track.id, pitch: pad.pitch }));
      row.append(reset);
    }
    for (const button of row.querySelectorAll("button")) button.addEventListener("pointerdown", (event) => event.stopPropagation());
    return row;
  }));
}

// ---- 読み込み: 画面側で 48kHz の生の波形にしてから渡す(WAV / MP3 / FLAC / OGG) ----
const toBase64 = (bytes) => {
  let text = "";
  for (let i = 0; i < bytes.length; i += 0x8000) text += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(text);
};

async function loadSample(trackId, pitch, file) {
  try {
    const decoder = new OfflineAudioContext(2, 1, 48000);
    const buffer = await decoder.decodeAudioData(await file.arrayBuffer());
    if (!buffer.length || buffer.duration > kMaxSampleSeconds) return notify("error.sampleLong", true);
    const channels = Math.min(2, buffer.numberOfChannels);
    const data = new Float32Array(buffer.length * channels);
    for (let c = 0; c < channels; c++) {
      const source = buffer.getChannelData(c);
      for (let i = 0; i < source.length; i++) data[i * channels + c] = source[i];
    }
    send({ type: "setSample", id: trackId, pitch, name: file.name, rate: buffer.sampleRate, channels,
      pcm: toBase64(new Uint8Array(data.buffer)) });
  } catch {
    notify("error.sample", true);
  }
}

// 1つなら落とした段へ。まとめて落とした時は、ファイル名から段を当てる
function loadFiles(files, pitch) {
  const track = rollTrack();
  if (!track?.drum || !files.length) return;
  if (files.length === 1) return loadSample(track.id, pitch ?? guessPad(files[0].name)?.pitch ?? 36, files[0]);
  const taken = new Set();
  const rest = [];
  for (const file of files) {
    const pad = guessPad(file.name);
    if (pad && !taken.has(pad.pitch)) { taken.add(pad.pitch); loadSample(track.id, pad.pitch, file); }
    else rest.push(file);
  }
  const free = [36, 38, 42, 46, 45, 47, 50, 39, 37, 44, 49, 51].filter((p) => !taken.has(p));
  rest.slice(0, free.length).forEach((file, i) => loadSample(track.id, free[i], file));
}

let pickFor = 36;
function pickSample(pitch) {
  pickFor = pitch;
  $("sample-file").value = "";
  $("sample-file").click();
}

// 落とした場所の段。パッドの上でも盤の上でもよい
function dropPitch(event) {
  if (!event.target.closest("#roll-scroll")) return undefined;
  const box = $("grid").getBoundingClientRect();
  const row = Math.floor((event.clientY - box.y) / (box.height / kDrumPads.length));
  return kDrumPads[row]?.pitch;
}

function showDropRow(pitch) {
  [...$("keys").children].forEach((row) => row.classList.toggle("dropping", Number(row.dataset.pitch) === pitch));
}

// ---- 試し聞き: 段の音を受け取って覚えておく ----
const padBuffers = new Map();  // 音の名前 → AudioBuffer
let wantedPad = null;

function previewPad(track, pitch) {
  if (!previewOn || !window.AudioContext) return;
  const key = track.pads?.[pitch]?.[0] ?? `builtin-${pitch}`;
  if (padBuffers.has(key)) return playPad(padBuffers.get(key), track);
  wantedPad = key;
  send({ type: "padAudio", id: track.id, pitch });
}

function playPad(buffer, track) {
  audio ??= new AudioContext();
  audio.resume();
  const source = audio.createBufferSource(), gain = audio.createGain();
  source.buffer = buffer;
  gain.gain.value = 0.55 * (track?.volume ?? 1) * (project?.master ?? 1);
  source.connect(gain).connect(audio.destination);
  source.start();
}

function receivePad({ key, rate, channels, pcm }) {
  if (!window.AudioContext) return;
  audio ??= new AudioContext();
  const data = new Float32Array(Uint8Array.from(atob(pcm), (c) => c.charCodeAt(0)).buffer);
  const buffer = audio.createBuffer(channels, data.length / channels, rate);
  for (let c = 0; c < channels; c++) {
    const target = buffer.getChannelData(c);
    for (let i = 0; i < target.length; i++) target[i] = data[i * channels + c];
  }
  padBuffers.set(key, buffer);
  if (wantedPad === key) playPad(buffer, rollTrack());
  wantedPad = null;
}

// ---- 切り替えとパラアウト ----
const setDrum = (track, drum) => send({ type: "setDrum", id: track.id, drum });
const splitDrums = (track) => send({ type: "splitDrums", id: track.id,
  groups: kDrumGroups.map(([key, pitches]) => ({ name: t(`drum.group.${key}`), pitches })) });

function buildDrums() {
  $("instrument").addEventListener("click", () => { const track = rollTrack(); if (track) setDrum(track, !track.drum); });
  $("split").addEventListener("click", () => { const track = rollTrack(); if (track) splitDrums(track); });
  $("sample-file").addEventListener("change", (event) => loadFiles([...event.target.files], pickFor));
  // ファイルを落とした時に、画面がそのファイルへ切り替わらないようにする
  const files = (event) => event.dataTransfer?.types.includes("Files");
  document.addEventListener("dragover", (event) => {
    if (!files(event)) return;
    event.preventDefault();
    const onRoll = rollOpen() && rollTrack()?.drum && event.target.closest("#roll");
    event.dataTransfer.dropEffect = onRoll ? "copy" : "none";
    showDropRow(onRoll ? dropPitch(event) : undefined);
  });
  document.addEventListener("dragleave", (event) => { if (!event.relatedTarget) showDropRow(); });
  document.addEventListener("drop", (event) => {
    if (!files(event)) return;
    event.preventDefault();
    showDropRow();
    if (rollOpen() && event.target.closest("#roll")) loadFiles([...event.dataTransfer.files], dropPitch(event));
  });
}
