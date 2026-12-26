"use strict";

// 808ベースのつまみの定義。本体の画面と、パネルのウィンドウの両方が読む
const bassKnobs = [
  { key: "decay", label: "DECAY", initial: 0.7759, text: (v) => `${(0.2 * 30 ** v).toFixed(2)} s` },
  { key: "punch", label: "PUNCH", initial: 0.4333, text: (v) => `${Math.round(v * 100)} %` },
  { key: "attack", label: "ATTACK", initial: 0.44, text: (v) => `${Math.round(v * 100)} %` },
  { key: "drive", label: "DRIVE", initial: 0.4182, text: (v) => `${Math.round(v * 100)} %` },
  { key: "tone", label: "TONE", initial: 0.6941, text: (v) => `${Math.round(400 * 20 ** v)} Hz` },
];
