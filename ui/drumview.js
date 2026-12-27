"use strict";

// ドラムサンプラーの本体(別ウィンドウ)。実機の面に、電源・液晶・つまみ・ボタン・横1列の平らなキーを置く。
// どれも本物の操作で、本体(DAW)のトラックとつながる。キーは DAW の段の数だけ右へ並ぶ。
// 面の形と影は drumgl.js が GPU で描き、ここは部品の場所と操作を受け持つ
const kDrumCodes = { kick: "KICK", snare: "SNARE", rim: "RIM", clap: "CLAP", closedHat: "C.HAT", pedalHat: "P.HAT", openHat: "O.HAT",
  lowTom: "L.TOM", midTom: "M.TOM", highTom: "H.TOM", crash: "CRASH", ride: "RIDE", splash: "SPLASH", china: "CHINA",
  tambourine: "TAMB", shaker: "SHAKER", triangle: "TRIANG" };
// パッドのつまみ(順番は src/core/Project.h の PadKnobs)と、そのままの値
const kPadKnobs = ["LEVEL", "PITCH", "ATTACK", "DECAY", "RELEASE", "BODY"];
const kFlatPad = [0.5, 0.5, 0, 1, 1, 0.5];
const kKeySlots = 16;

function createDrumView(host) {
  const make = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const button = (className, run, icon) => {
    const node = make("button", className);
    node.type = "button";
    if (icon) node.append(drumIcon(icon));
    node.addEventListener("click", run);
    return node;
  };
  // 名札の付いた部品の置き場
  const slot = (className, caption, control) => {
    const box = make("div", `drum-slot ${className}`);
    box.append(make("span", "drum-cap", caption), control);
    return box;
  };

  const node = make("div");
  node.id = "drum-panel";
  let state = null, picked = null, face = null, running = 0, heard = 0, asked = "";
  const lamps = new Map();  // 光と押し込みが消えていく途中の部品 → 始まった時刻

  // つまみ: 上下に引くか、ホイール。ダブルクリックでそのままの値へ
  function knob(className, caption, flat, change) {
    const control = make("div", "drum-knob");
    control.tabIndex = 0;
    control.setAttribute("role", "slider");
    control.setAttribute("aria-label", caption);
    const part = { node: control, value: flat, dark: false };
    part.set = (value) => {
      part.value = Math.max(0, Math.min(1, value));
      control.setAttribute("aria-valuenow", String(Math.round(part.value * 100)));
      face?.draw();
    };
    const move = (value, done) => { part.set(value); change(part.value, done); showScreen(); };
    control.addEventListener("pointerdown", (event) => {
      if (event.button !== 0) return;
      control.setPointerCapture(event.pointerId);
      part.held = true;
      const from = part.value, y = event.clientY;
      const drag = (next) => move(from + (y - next.clientY) / (innerWidth * 0.18), false);
      control.addEventListener("pointermove", drag);
      control.addEventListener("lostpointercapture", () => {
        control.removeEventListener("pointermove", drag);
        part.held = false;
        move(part.value, true);
      }, { once: true });
    });
    control.addEventListener("wheel", (event) => { event.preventDefault(); move(part.value - Math.sign(event.deltaY) * 0.04, true); }, { passive: false });
    control.addEventListener("dblclick", () => move(flat, true));
    control.addEventListener("keydown", (event) => {
      const way = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[event.key];
      if (way) { event.preventDefault(); event.stopPropagation(); move(part.value + way * 0.04, true); }
    });
    part.box = slot(`drum-dial ${className}`, caption, control);
    return part;
  }

  const power = button("drum-power", () => host.tell("power"), "power");
  power.setAttribute("aria-label", "MUTE");
  const lcd = createDrumLcd();
  const screen = make("section", "drum-screen");
  screen.append(lcd.node);
  const midi = createDrumMidi((action, more) => host.tell(action, more));
  const volume = knob("drum-volume", "VOLUME", 0.89, (value, done) => host.tell("volume", { value, commit: done }));
  const tempo = knob("drum-tempo", "TEMPO", 0.33, (value, done) => done && host.tell("tempo", { value }));
  const padKnobs = kPadKnobs.map((caption, i) => knob(`drum-pk${i}`, caption, kFlatPad[i], (value, done) => {
    const pad = padOf(picked);
    if (!pad) return;
    pad.knobs = padKnobs.map((other) => other.value);
    if (done) host.tell("shape", { pitch: picked, values: pad.knobs });
  }));
  padKnobs[0].dark = true;

  const input = make("input");
  input.type = "file";
  input.accept = ".wav,.mp3,.flac,.ogg,audio/*";
  input.hidden = true;
  let target = null;
  const load = button("drum-btn", () => { target = picked; input.value = ""; input.click(); }, "load");
  const reset = button("drum-btn", () => {
    const pad = padOf(picked);
    if (pad?.file) host.reset(picked);
    host.tell("shape", { pitch: picked, values: kFlatPad });
  }, "reset");
  const prev = button("drum-btn", () => host.tell("preset", { step: -1 }), "prev");
  const next = button("drum-btn", () => host.tell("preset", { step: 1 }), "next");
  const play = button("drum-btn", () => host.tell("play"), "play");
  const rec = button("drum-btn", () => host.tell("rec"), "rec");
  const controls = [[load, "LOAD", "drum-load"], [reset, "INIT", "drum-init"], [prev, "PRESET-", "drum-prev"], [next, "PRESET+", "drum-next"], [play, "PLAY", "drum-play"], [rec, "REC", "drum-rec"]];
  for (const [control, caption] of controls) control.setAttribute("aria-label", caption);

  const close = button("drum-close", () => host.close(), "close");
  const brand = make("div", "drum-brand");
  const logo = make("img");
  logo.src = "icon.svg";
  logo.alt = "";
  brand.append(logo, make("b", "", "DROPA"));
  const model = make("div", "drum-model");
  model.append(make("b", "", "dropa drum"), make("small", "", "DIGITAL PERCUSSION SAMPLER"));
  const keys = make("div", "drum-keys");
  keys.addEventListener("wheel", (event) => { event.preventDefault(); keys.scrollLeft += event.deltaY + event.deltaX; }, { passive: false });
  keys.addEventListener("scroll", () => face?.draw());
  const tray = make("div", "drum-tray");
  tray.append(keys);
  const chain = make("div", "drum-chain");  // ATTACK — DECAY — RELEASE をつなぐ線
  node.append(chain, power, screen, midi.node, volume.box, tempo.box, ...padKnobs.map((part) => part.box),
    ...controls.map(([control, caption, name]) => slot(name, caption, control)), brand, model, tray, close, input);

  const padOf = (pitch) => state?.pads.find((pad) => pad.pitch === pitch);
  const fade = (part, ms) => (lamps.has(part) ? Math.max(0, 1 - (performance.now() - lamps.get(part)) / ms) : 0);
  const partsNow = () => [
    { kind: "screen", node: screen },
    { kind: "power", node: power, state: state?.mute ? 0 : 1 },
    ...controls.map(([control]) => ({ kind: "button", node: control, press: fade(control, 160),
      state: (control === play && state?.playing) || (control === rec && state?.rec) ? 1 : 0 })),
    ...[volume, tempo, ...padKnobs].map((part) => ({ kind: part.dark ? "black" : "knob", node: part.node, state: part.value })),
    { kind: "jack", node: midi.jack, state: midi.connected() ? 1 : 0 },
    { kind: "round", node: close },
    { kind: "tray", node: tray },
    ...[...keys.children].map((key) => (key.classList.contains("drum-pad")
      ? { kind: key.classList.contains("black") ? "darkKey" : "key", node: key, state: key.classList.contains("picked") ? 1 : 0, glow: fade(key, 420), press: fade(key, 140) }
      : { kind: "slot", node: key })),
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
  for (const [control] of controls) control.addEventListener("pointerdown", () => light(control));

  // 液晶の中身。波形は本体が作った「いま鳴る音」
  function showScreen() {
    const pad = padOf(picked);
    if (!pad) return;
    const index = [...keys.children].findIndex((key) => Number(key.dataset.pitch) === picked);
    const [level, pitch, attack, decay, release, body] = padKnobs.map((part) => part.value);
    const signed = (value) => `${value > 0 ? "+" : ""}${value}`;
    lcd.draw({
      preset: `PRESET ${state.preset?.number ?? 0}:${state.preset?.name ?? "USER"}`,
      status: state.mute ? "MUTE" : state.rec ? "REC" : state.playing ? "PLAY" : `BPM ${Math.round(40 + tempo.value * 200)}`,
      title: `${String(index + 1).padStart(2, "0")} ${kDrumCodes[pad.key] ?? pad.name}`,
      source: pad.file ? pad.file : "PRESET SOUND",
      peaks: state.wave?.pitch === picked ? state.wave.peaks : [],
      values: [["LV", Math.round(level * 99)], ["PT", signed(Math.round((pitch - 0.5) * 24))], ["AT", Math.round(attack * 99)],
        ["DC", Math.round(decay * 99)], ["RL", Math.round(release * 99)], ["BD", signed(Math.round((body - 0.5) * 99))]],
    });
  }

  // 選んだパッドのつまみを合わせ、波形を頼む(音が変わった時だけ)
  function select(pitch) {
    picked = pitch;
    const pad = padOf(picked);
    const values = pad?.knobs ?? kFlatPad;
    padKnobs.forEach((part, i) => { if (!part.held) part.set(values[i]); });
    for (const key of keys.children) key.classList.toggle("picked", Number(key.dataset.pitch) === picked);
    const want = JSON.stringify([state.id, picked, pad?.file, values]);
    if (want !== asked) { asked = want; host.tell("select", { pitch: picked }); }
    showScreen();
    face?.draw();
  }

  // silent: MIDI で鳴らした分は、光るだけ
  function hit(pitch, silent) {
    select(pitch);
    light([...keys.children].find((key) => Number(key.dataset.pitch) === pitch));
    if (!silent) host.hit(pitch);
  }

  async function read(pitch, chosen) {
    try {
      const sample = await decodeSample(chosen);
      if (sample) host.sample(pitch, sample);
    } catch { /* 読めないファイルは、音が変わらないことで分かる */ }
  }
  input.addEventListener("change", () => { if (input.files[0]) read(target ?? picked, input.files[0]); });

  function makeKey(pad, index) {
    const key = button(`drum-pad${index % 4 ? "" : " black"}`, () => {});
    key.dataset.pitch = pad.pitch;
    key.setAttribute("aria-label", pad.name);
    key.append(make("em", "", String(index + 1)), make("span", "", kDrumCodes[pad.key] ?? pad.name));
    key.addEventListener("pointerdown", (event) => { if (event.button === 0) hit(pad.pitch); });
    key.addEventListener("dragover", (event) => { event.preventDefault(); key.classList.add("dropping"); });
    key.addEventListener("dragleave", () => key.classList.remove("dropping"));
    key.addEventListener("drop", (event) => {
      event.preventDefault();
      key.classList.remove("dropping");
      if (event.dataTransfer.files[0]) { select(pad.pitch); read(pad.pitch, event.dataTransfer.files[0]); }
    });
    return key;
  }
  // ファイルを窓へ持ってきた時と、離れた・落とした時
  const taking = (on) => node.classList.toggle("taking", on);
  node.addEventListener("dragover", (event) => { event.preventDefault(); taking(true); });
  node.addEventListener("dragleave", (event) => { if (!node.contains(event.relatedTarget)) taking(false); });
  node.addEventListener("drop", (event) => { event.preventDefault(); taking(false); });
  new ResizeObserver(() => showScreen()).observe(screen);

  function show(data) {
    const grown = state && state.id === data.id && data.pads.length > state.pads.length;
    state = data;
    // 内蔵の楽器は低い順に左から。足した段はその右に並ぶ
    const pads = [...data.pads].sort((a, b) => (a.key === "custom") - (b.key === "custom") || a.pitch - b.pitch);
    const add = button("drum-add", () => host.add(), "add");
    add.setAttribute("aria-label", data.text.add);
    const empty = Array.from({ length: Math.max(0, kKeySlots - pads.length - 1) }, () => make("span", "drum-empty"));
    const left = keys.scrollLeft;
    keys.replaceChildren(...pads.map(makeKey), add, ...empty);
    keys.scrollLeft = grown ? keys.scrollWidth : left;
    close.setAttribute("aria-label", data.text.close);
    if (!volume.node.matches(":active")) volume.set(data.volume ?? volume.value);
    tempo.set(((data.bpm ?? 120) - 40) / 200);
    midi.show(data.midi, data.text);
    face ??= createDrumFace(node, partsNow, tray);
    select(padOf(picked) ? picked : pads[0]?.pitch ?? 36);
    if (data.hit && data.hit.count !== heard) {
      heard = data.hit.count;
      if (padOf(data.hit.pitch)) hit(data.hit.pitch, true);
    }
  }

  return { node, show };
}
