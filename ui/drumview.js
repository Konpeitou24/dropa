"use strict";

// ドラムサンプラーの本体(別ウィンドウ)。実機のような面に、液晶・操作ボタン・横1列のキーを置く。
// キーは DAW の段と同じ数だけ右へ並び、末尾の「+」で段が増える。
//   host: hit(pitch) / sample(pitch, 読んだ波形) / reset(pitch) / add() / close() / tell(action, more)
// 面は drumgl.js が GPU で描く(描けない時は CSS の見た目)
function createDrumView(host) {
  const make = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const button = (className, run) => {
    const node = make("button", className);
    node.type = "button";
    node.addEventListener("click", run);
    return node;
  };
  const node = make("div");
  node.id = "drum-panel";
  const screws = ["a", "b", "c", "d"].map((corner) => make("i", `drum-screw ${corner}`));
  const head = make("header");
  const logo = make("img");
  logo.src = "icon.svg";
  logo.alt = "";
  const close = button("drum-close", () => host.close());
  close.append(drumIcon("close"));
  const brand = make("div", "drum-brand"), model = make("div", "drum-model");
  brand.append(logo, make("b", "", "DROPA"));
  model.append(make("b", "", "dropa drum"), make("small", "", "DIGITAL PERCUSSION SAMPLER"));
  head.append(brand, model);

  // 液晶: 番号・名前・音の出どころと、波形(読み込んだ音)か楽器の絵
  const screen = make("section", "drum-screen");
  const part = make("span", "drum-part"), source = make("span", "drum-source");
  const art = make("div", "drum-art"), name = make("b"), file = make("span", "drum-file");
  screen.append(part, source, art, name, file);
  const input = make("input");
  input.type = "file";
  input.accept = ".wav,.mp3,.flac,.ogg,audio/*";
  input.hidden = true;
  const load = button("drum-load", () => { input.value = ""; input.click(); });
  const reset = button("drum-reset", () => host.reset(picked));
  const play = button("drum-play", () => hit(picked));
  play.append(drumIcon("play"));
  load.append(drumIcon("load"));
  reset.append(drumIcon("reset"));
  const tools = make("div", "drum-tools");
  for (const [control, caption] of [[play, "PLAY"], [load, "LOAD"], [reset, "INIT"]]) {
    const slot = make("label");
    slot.append(make("span", "", caption), control);
    tools.append(slot);
  }
  const keys = make("div", "drum-keys");
  // ホイールの縦回しで、キーの列を横へ送る
  keys.addEventListener("wheel", (event) => {
    event.preventDefault();
    keys.scrollLeft += event.deltaY + event.deltaX;
  }, { passive: false });
  const midi = createDrumMidi((action, more) => host.tell(action, more));
  const tray = make("div", "drum-tray");
  tray.append(keys);
  node.append(...screws, head, close, screen, tools, midi.node, tray, input);
  const lamps = new Map();  // ランプと押し込みが消えていく途中の部品 → 始まった時刻
  let face = null, running = 0;
  const fade = (part, ms) => (lamps.has(part) ? Math.max(0, 1 - (performance.now() - lamps.get(part)) / ms) : 0);
  const partsNow = () => [
    { kind: "screen", node: screen },
    ...[play, load, reset].map((control) => ({ kind: "button", node: control, state: control.disabled ? 2 : 0, press: fade(control, 160) })),
    { kind: "jack", node: midi.jack, state: midi.connected() ? 1 : 0 },
    { kind: "knob", node: close },
    { kind: "tray", node: tray },
    ...[...keys.children].map((key) => (key.classList.contains("drum-add")
      ? { kind: "slot", node: key }
      : { kind: "key", node: key, state: key.classList.contains("picked") ? 1 : 0, glow: fade(key, 420), press: fade(key, 140) })),
  ];
  // 光っている間だけ描き続ける
  function run() {
    running = 0;
    if (!face) return;
    face.paint();
    for (const [part, at] of lamps) if (performance.now() - at > 450) lamps.delete(part);
    if (lamps.size) running = requestAnimationFrame(run);
    else face.draw();
  }
  const light = (part) => { if (part) lamps.set(part, performance.now()); running ||= requestAnimationFrame(run); };
  for (const control of [play, load, reset]) control.addEventListener("pointerdown", () => light(control));
  keys.addEventListener("scroll", () => face?.draw());
  const waves = new Map();  // 読み込んだ音の形(この画面を開いている間だけ)
  let state = null, picked = null, target = null;
  const padOf = (pitch) => state.pads.find((pad) => pad.pitch === pitch);
  async function read(pitch, chosen) {
    try {
      const sample = await decodeSample(chosen);
      if (sample) {
        waves.set(sample.name, peaksOf(sample));
        return host.sample(pitch, sample);
      }
      file.textContent = state.text.tooLong;
    } catch {
      file.textContent = state.text.broken;
    }
  }
  input.addEventListener("change", () => { if (input.files[0]) read(target ?? picked, input.files[0]); });
  load.addEventListener("click", () => { target = picked; }, true);

  // 波形(32bit 浮動小数の base64)を、画面に描く高さへまとめる
  function peaksOf({ pcm }) {
    const text = atob(pcm), bytes = new Uint8Array(text.length);
    for (let i = 0; i < text.length; i++) bytes[i] = text.charCodeAt(i);
    const data = new Float32Array(bytes.buffer), peaks = new Array(48).fill(0);
    for (let i = 0; i < data.length; i++) {
      const slot = Math.floor((i * 48) / data.length);
      peaks[slot] = Math.max(peaks[slot], Math.abs(data[i]));
    }
    return peaks;
  }

  function showPicked() {
    const pad = padOf(picked);
    const index = [...keys.querySelectorAll(".drum-pad")].findIndex((key) => Number(key.dataset.pitch) === picked);
    part.textContent = `PART ${String(index + 1).padStart(2, "0")}`;
    source.textContent = pad?.file ? "SAMPLE" : "PRESET";
    name.textContent = pad?.name ?? "";
    file.textContent = pad?.file ?? "";
    reset.disabled = !pad?.file;
    const peaks = waves.get(pad?.file);
    art.classList.toggle("wave", !!peaks);
    art.replaceChildren(...(peaks ? peaks.map((peak) => {
      const bar = make("i");
      bar.style.height = `${Math.max(3, Math.min(1, peak) * 100)}%`;
      return bar;
    }) : [drumIcon(pad?.key)]));
    for (const cell of keys.children) cell.classList.toggle("picked", Number(cell.dataset.pitch) === picked);
  }

  // silent: MIDI で鳴らした分は、光るだけ
  function hit(pitch, silent) {
    picked = pitch;
    showPicked();
    const cell = [...keys.children].find((other) => Number(other.dataset.pitch) === pitch);
    cell?.animate([{ transform: "translateY(3%)" }, {}], { duration: 140, easing: "ease-out" });
    light(cell);
    art.animate([{ filter: "brightness(2.2)" }, {}], { duration: 220, easing: "ease-out" });
    if (!silent) host.hit(pitch);
  }

  // ファイルを窓へ持ってきた時と、離れた・落とした時
  const taking = (on) => node.classList.toggle("taking", on);
  node.addEventListener("dragover", (event) => { event.preventDefault(); taking(true); });
  node.addEventListener("dragleave", (event) => { if (!node.contains(event.relatedTarget)) taking(false); });
  node.addEventListener("drop", (event) => { event.preventDefault(); taking(false); });

  function makeKey(pad, number) {
    const cell = button(pad.file ? "drum-pad own" : "drum-pad", () => {});
    cell.dataset.pitch = pad.pitch;
    const mark = drumIcon("load");
    mark.classList.add("drop-mark");
    cell.append(make("i"), make("em", "", String(number)), drumIcon(pad.key), mark, make("span", "", pad.name));
    cell.addEventListener("pointerdown", (event) => { if (event.button === 0) hit(pad.pitch); });
    cell.addEventListener("dragover", (event) => { event.preventDefault(); cell.classList.add("dropping"); });
    cell.addEventListener("dragleave", () => cell.classList.remove("dropping"));
    cell.addEventListener("drop", (event) => {
      event.preventDefault();
      cell.classList.remove("dropping");
      if (event.dataTransfer.files[0]) { picked = pad.pitch; showPicked(); read(pad.pitch, event.dataTransfer.files[0]); }
    });
    return cell;
  }

  let heard = 0;
  function show(next) {
    // 段が増えた時は、増えた方(右端)が見えるようにする
    const grown = state && state.id === next.id && next.pads.length > state.pads.length;
    state = next;
    node.style.setProperty("--tc", next.color);
    load.dataset.tip = next.text.load;
    reset.dataset.tip = next.text.reset;
    play.dataset.tip = next.text.play;
    for (const [control, label] of [[load, next.text.load], [reset, next.text.reset], [play, next.text.play], [close, next.text.close]]) control.setAttribute("aria-label", label);
    // 内蔵の楽器は低い順に左から。足した段はその右に並ぶ
    const pads = [...next.pads].sort((a, b) => (a.key === "custom") - (b.key === "custom") || a.pitch - b.pitch);
    const add = button("drum-add", () => host.add());
    add.setAttribute("aria-label", next.text.add);
    add.append(drumIcon("add"));
    const left = keys.scrollLeft;
    keys.replaceChildren(...pads.map((pad, i) => makeKey(pad, i + 1)), add);
    keys.scrollLeft = grown ? keys.scrollWidth : left;
    if (!padOf(picked)) picked = pads[0]?.pitch ?? 36;
    showPicked();
    midi.show(next.midi, next.text);
    face ??= createDrumFace(node, partsNow, tray);
    if (next.hit && next.hit.count !== heard) {
      heard = next.hit.count;
      if (padOf(next.hit.pitch)) hit(next.hit.pitch, true);
    }
    face?.draw();
  }

  return { node, show };
}
