"use strict";

// ドラムの画面の楽器アイコン(自作。24×24 の線画)。塗る所だけ class="fill"
const kDrumIcons = (() => {
  const cymbal = (y, wide = 10) => `<path d="M${12 - wide} ${y}Q12 ${y - 4.5} ${12 + wide} ${y}Q12 ${y + 1.6} ${12 - wide} ${y}Z"/>`;
  const stand = (y) => `<path d="M12 ${y}V21M12 18l-4 3M12 18l4 3"/>`;
  const drumShell = (top, bottom, rx) => `<ellipse cx="12" cy="${top}" rx="${rx}" ry="2.6"/><path d="M${12 - rx} ${top}V${bottom}a${rx} 2.6 0 0 0 ${2 * rx} 0V${top}"/>`;
  return {
    kick: `<circle cx="12" cy="11.5" r="8.5"/><circle cx="12" cy="11.5" r="4.5"/><circle class="fill" cx="12" cy="11.5" r="1.6"/><path d="M6 17.5L3.5 21.5M18 17.5l2.5 4"/>`,
    snare: `${drumShell(8.5, 15.5, 9)}<path d="M7 11v6.5M12 11.2v6.8M17 11v6.5"/>`,
    rim: `${drumShell(11, 17, 8.5)}<path d="M3 4l17 7.5"/><circle class="fill" cx="3" cy="4" r="1.4"/>`,
    clap: `<path d="M8.5 20.5L4 14a1.6 1.6 0 0 1 2.600-1.900L9 14.5 7.500 8a1.6 1.6 0 0 1 3.100-.8l2 6.800.4-7a1.6 1.6 0 0 1 3.200.2l-.2 7.300 1.800-3.500a1.500 1.500 0 0 1 2.700 1.300L16.500 20.500Z"/><path d="M5 5l1.5 2M13 1.5V4M20 5l-1.5 2"/>`,
    closedHat: `${cymbal(9)}<path d="M2 10.500Q12 15 22 10.500Q12 9 2 10.500"/><path d="M12 3v3.500"/>${stand(12.5)}`,
    openHat: `${cymbal(6.5)}<path d="M2 13Q12 17.500 22 13Q12 11.500 2 13Z"/><path d="M12 2v2M12 8v3"/>${stand(15)}`,
    pedalHat: `${cymbal(7)}<path d="M2 8.500Q12 12 22 8.500M12 10.500V18"/><path class="fill" d="M5 21.500l13-4.500 1 2.500-3 2Z"/>`,
    highTom: drumShell(8, 14, 6.5),
    midTom: drumShell(7.5, 15.5, 7.5),
    lowTom: `${drumShell(6, 16, 8.500)}<path d="M5 17v5M19 17v5"/>`,
    crash: `<g transform="rotate(-14 12 10)">${cymbal(11)}</g>${stand(9.5)}<path d="M19 2v3M22 4.500l-2 2M15.500 2.500l1.500 2"/>`,
    ride: `${cymbal(11, 11)}<circle class="fill" cx="12" cy="7.800" r="1.500"/>${stand(11.800)}`,
    splash: `${cymbal(10, 6.500)}${stand(10.500)}<path d="M5 4l2 2M19 4l-2 2"/>`,
    china: `<path d="M1.500 7Q3 10 6 9.500Q12 4 18 9.500Q21 10 22.500 7"/>${stand(7.500)}`,
    triangle: `<path d="M12 4L3 19.500H18"/><path d="M12 4l9 15.500M12 1v3M17 9l5-3"/>`,
    shaker: `<rect x="8" y="3" width="8" height="18" rx="4" transform="rotate(35 12 12)"/><path d="M3 8l2 1.500M2.500 12.500H5M21 16l-2-1.500M21.500 11.500H19"/>`,
    tambourine: `<circle cx="12" cy="12" r="9"/><circle cx="12" cy="12" r="5.500"/><circle class="fill" cx="12" cy="4.800" r="1.500"/><circle class="fill" cx="18.300" cy="15.600" r="1.500"/><circle class="fill" cx="5.700" cy="15.600" r="1.500"/>`,
    custom: `<path d="M3 10v4M7 6v12M11 3v18M15 8v8M19 5v14M22.500 11v2"/>`,
    din: `<circle cx="12" cy="12" r="9"/><circle class="fill" cx="6.500" cy="12" r="1.200"/><circle class="fill" cx="8.100" cy="8.100" r="1.200"/><circle class="fill" cx="12" cy="6.500" r="1.200"/><circle class="fill" cx="15.900" cy="8.100" r="1.200"/><circle class="fill" cx="17.500" cy="12" r="1.200"/><path d="M10.500 21v-3.500h3V21"/>`,
    unplugged: `<path d="M3 21l4-4M6 14l4 4a3 3 0 0 0 4-4l-4-4a3 3 0 0 0-4 4ZM21 3l-4 4M18 10l-4-4a3 3 0 0 1 4-2l2 2a3 3 0 0 1-2 4Z"/>`,
    power: `<path d="M12 3v8"/><path d="M7 6.500a8 8 0 1 0 10 0"/>`,
    speaker: `<path class="fill" d="M4 9h3l5-4v14l-5-4H4Z"/><path d="M15.500 9a4.500 4.500 0 0 1 0 6M18 6.500a8 8 0 0 1 0 11"/>`,
    rec: `<circle class="fill" cx="12" cy="12" r="6.500"/>`,
    prev: `<path d="M15 5l-7 7 7 7"/>`,
    next: `<path d="M9 5l7 7-7 7"/>`,
    play: `<path class="fill" d="M7 4.5v15L20 12Z"/>`,
    add: `<path d="M12 5v14M5 12h14"/>`,
    load: `<path d="M3 19V5h6l2 2.500h10V19Z"/><path d="M12 16.500v-6M9 13.500l3-3 3 3"/>`,
    trash: `<path d="M4 7h16M9.500 7V4.500h5V7M6 7l1 13h10l1-13M10 11v5M14 11v5"/>`,
    reset: `<path d="M8 5L3.500 9.500 8 14"/><path d="M4 9.500h10a6 6 0 0 1 0 12H9"/>`,
    close: `<path d="M5 5l14 14M19 5L5 19"/>`,
  };
})();

function drumIcon(name) {
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 0 24 24");
  svg.classList.add("drum-icon");
  svg.innerHTML = kDrumIcons[name] ?? kDrumIcons.custom;
  return svg;
}

// ロゴ「dropa drum」(自作の字形)。太い線と正円で詰めて組み、下の行は同じ幅にそろえる
function drumWordmark() {
  const bowl = (x) => `M${x - 34} 100a34 34 0 1 0 68 0a34 34 0 1 0-68 0`;
  const d = (x) => `${bowl(x)}M${x + 34} 0V150`;
  const r = (x) => `M${x} 150V50M${x} 100a34 34 0 0 1 34-34h6`;
  const svg = document.createElementNS("http://www.w3.org/2000/svg", "svg");
  svg.setAttribute("viewBox", "0 -2 936 262");
  svg.setAttribute("role", "img");
  svg.setAttribute("aria-label", "dropa drum");
  svg.classList.add("drum-wordmark");
  svg.innerHTML = `<path d="${d(50)}${r(124)}${bowl(220)}M294 50V196${bowl(328)}${bowl(436)}M470 50V150${d(566)}${r(640)}M704 50V100a34 34 0 0 0 68 0M772 50V150M812 150V50M812 92a27 27 0 0 1 54 0V150M866 92a27 27 0 0 1 54 0V150"/>`
    + `<text x="4" y="252" textLength="928" lengthAdjust="spacing">DIGITAL PERCUSSION SAMPLER</text>`;
  return svg;
}
