"use strict";

// ドラムサンプラーの本体(別ウィンドウ)。パッドを叩くと鳴り、選んだパッドの音を差し替えられる。
//   host: hit(pitch) / sample(pitch, 読んだ波形) / reset(pitch) / close()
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
  const head = make("header");
  const logo = make("img");
  logo.src = "icon.svg";
  logo.alt = "";
  const close = button("drum-close", () => host.close());
  close.textContent = "×";
  head.append(logo, make("b", "", "Dropa"), make("small", "", "DRUM SAMPLER"), close);

  const screen = make("section", "drum-screen");
  const name = make("b"), file = make("span"), bars = make("div", "drum-wave");
  for (let i = 0; i < 32; i++) bars.append(make("i"));
  screen.append(name, file, bars);
  const input = make("input");
  input.type = "file";
  input.accept = ".wav,.mp3,.flac,.ogg,audio/*";
  input.hidden = true;
  const load = button("drum-load", () => { input.value = ""; input.click(); });
  const reset = button("drum-reset", () => host.reset(picked));
  const tools = make("div", "drum-tools");
  tools.append(load, reset, input);
  const grid = make("div", "drum-grid");
  node.append(head, screen, tools, grid);

  let state = null, picked = null, target = null;
  const padOf = (pitch) => state.pads.find((pad) => pad.pitch === pitch);
  async function read(pitch, chosen) {
    try {
      const sample = await decodeSample(chosen);
      if (sample) return host.sample(pitch, sample);
      file.textContent = state.text.tooLong;
    } catch {
      file.textContent = state.text.broken;
    }
  }
  input.addEventListener("change", () => { if (input.files[0]) read(target ?? picked, input.files[0]); });
  load.addEventListener("click", () => { target = picked; }, true);

  function showPicked() {
    const pad = padOf(picked);
    name.textContent = pad?.name ?? "";
    file.textContent = pad?.file ?? state.text.builtin;
    reset.disabled = !pad?.file;
    for (const cell of grid.children) cell.classList.toggle("picked", Number(cell.dataset.pitch) === picked);
    // 画面の棒は、パッドごとに決まった形(減衰する波)
    [...bars.children].forEach((bar, i) => {
      bar.style.height = `${Math.max(6, 100 * Math.exp(-i / (6 + (picked % 7) * 2)) * (0.55 + 0.45 * Math.abs(Math.sin(i * (picked % 5 + 1.3)))))}%`;
    });
  }

  function hit(pitch) {
    picked = pitch;
    showPicked();
    const cell = [...grid.children].find((other) => Number(other.dataset.pitch) === pitch);
    cell?.animate([{ background: "var(--tc)", color: "#141518" }, {}], { duration: 220, easing: "ease-out" });
    host.hit(pitch);
  }

  function show(next) {
    state = next;
    node.style.setProperty("--tc", next.color);
    load.textContent = next.text.load;
    reset.textContent = next.text.reset;
    close.title = next.text.close;
    // 低い楽器ほど下の段に置く(実機のパッドと同じ並び)
    const pads = [...next.pads].sort((a, b) => a.pitch - b.pitch);
    const rows = Math.max(2, Math.min(4, Math.ceil(pads.length / 4)));
    const columns = Math.max(4, Math.ceil(pads.length / rows));
    grid.style.gridTemplateRows = `repeat(${rows}, minmax(0, 1fr))`;
    grid.style.gridTemplateColumns = `repeat(${columns}, minmax(0, 1fr))`;
    const cells = [];
    for (let row = rows - 1; row >= 0; row--) {
      for (let column = 0; column < columns; column++) {
        const pad = pads[row * columns + column];
        if (!pad) { cells.push(make("span", "drum-empty")); continue; }
        const cell = button(pad.file ? "drum-pad own" : "drum-pad", () => {});
        cell.dataset.pitch = pad.pitch;
        cell.title = pad.file ?? pad.name;
        cell.append(make("span", "", pad.name));
        cell.addEventListener("pointerdown", (event) => { if (event.button === 0) hit(pad.pitch); });
        cell.addEventListener("dragover", (event) => { event.preventDefault(); cell.classList.add("dropping"); });
        cell.addEventListener("dragleave", () => cell.classList.remove("dropping"));
        cell.addEventListener("drop", (event) => {
          event.preventDefault();
          cell.classList.remove("dropping");
          if (event.dataTransfer.files[0]) { picked = pad.pitch; showPicked(); read(pad.pitch, event.dataTransfer.files[0]); }
        });
        cells.push(cell);
      }
    }
    grid.replaceChildren(...cells);
    if (!padOf(picked)) picked = pads[0]?.pitch ?? 36;
    showPicked();
  }

  return { node, show };
}
