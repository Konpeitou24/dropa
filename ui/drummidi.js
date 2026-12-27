"use strict";

// ドラムの画面の MIDI IN。端子を押すと、上に機器の一覧が出る。つなぐのは本体の側で、ここは選ぶだけ。
//   tell(action, more): 本体へ知らせる
function createDrumMidi(tell) {
  const make = (tag, className, text) => {
    const node = document.createElement(tag);
    if (className) node.className = className;
    if (text !== undefined) node.textContent = text;
    return node;
  };
  const node = make("div", "drum-midi");
  const jack = make("button", "drum-jack");
  jack.type = "button";
  jack.setAttribute("aria-label", "MIDI IN");
  jack.setAttribute("aria-expanded", "false");
  jack.append(drumIcon("din"));
  const list = make("div", "drum-devices");
  list.hidden = true;
  node.append(make("span", "", "MIDI IN"), jack, list);

  let midi = { list: null, selected: "" }, text = {};
  function fill() {
    const devices = midi.list ?? [];
    const rows = devices.map(({ id, name }) => {
      const row = make("button", id === midi.selected ? "on" : "");
      row.type = "button";
      row.append(make("i"), make("span", "", name));
      // つないでいる機器をもう一度押すと外れる
      row.addEventListener("click", () => tell("midiPick", { device: id === midi.selected ? "" : id }));
      return row;
    });
    if (!rows.length) {
      const empty = make("p");
      empty.append(drumIcon("unplugged"), make("span", "", midi.denied ? text.denied : midi.list ? text.none : "…"));
      rows.push(empty);
    }
    list.replaceChildren(...rows);
  }
  function open(on) {
    list.hidden = !on;
    jack.setAttribute("aria-expanded", String(on));
    if (on) { fill(); tell("midi"); }
  }
  jack.addEventListener("click", () => open(list.hidden));
  document.addEventListener("pointerdown", (event) => { if (!node.contains(event.target)) open(false); }, true);

  return {
    node, jack,
    show(next, words) { midi = next ?? midi; text = words; fill(); },
    connected: () => !!midi.selected && !!midi.list?.some(({ id }) => id === midi.selected),
  };
}
