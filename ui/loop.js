"use strict";

// 目盛りを右で引くと、その小節をくり返し再生する。中を右で押すと解除。
// 選んだ範囲は、選んでいるトラックのフォーカス(下の打ち込み)にもなる
let loop = null;  // { from, to } 拍

(() => {
  const ruler = $("ruler");
  const box = element("div", "");
  box.id = "loop-range";
  box.hidden = true;
  box.append(icon("loop"));
  $("ruler-row").append(box);
  let project_ = null;

  const inner = () => {
    const rect = ruler.getBoundingClientRect(), pad = parseFloat(getComputedStyle(ruler).paddingLeft);
    return { left: rect.x + pad, width: rect.width - pad * 2 };
  };
  const beatAt = (x) => {
    const { left, width } = inner();
    return viewBar * 4 + (Math.min(width - 1, Math.max(0, x - left)) / width) * barsInView() * 4;
  };

  window.showLoop = () => {
    // 別の曲を開いたら、前の曲の範囲は持ち越さない
    if (project_ !== project?.path) {
      project_ = project?.path;
      if (loop) set(null);
    }
    const count = barsInView() * 4;
    const from = loop && Math.max(0, loop.from - viewBar * 4), to = loop && Math.min(count, loop.to - viewBar * 4);
    box.hidden = !loop || to <= from;
    if (box.hidden) return;
    const { left, width } = inner(), home = $("ruler-row").getBoundingClientRect().x;
    box.style.left = `${left - home + (from / count) * width}px`;
    box.style.width = `${((to - from) / count) * width}px`;
  };
  function set(next) {
    loop = next;
    send({ type: "setLoop", from: next?.from ?? 0, to: next?.to ?? 0 });
    window.showLoop();
  }

  ruler.addEventListener("contextmenu", (event) => event.preventDefault());
  ruler.addEventListener("pointerdown", (event) => {
    if (event.button !== 2 || !project) return;
    event.preventDefault();
    const anchor = barStart(beatAt(event.clientX)), x = event.clientX;
    const inside = !!loop && anchor >= loop.from && anchor < loop.to;
    let next = { from: anchor, to: anchor + 4 };
    const preview = () => {
      const kept = loop;
      loop = next;
      window.showLoop();
      loop = kept;
    };
    if (!inside) preview();
    drag(ruler, event, (dx) => {
      const bar = barStart(beatAt(x + dx));
      next = { from: Math.min(anchor, bar), to: Math.max(anchor, bar) + 4 };
      preview();
    }, (moved) => {
      if (inside && !moved) return set(null);
      set(next);
      const id = selectedTrack ?? project.tracks[0]?.id;
      if (project.tracks.some((track) => track.id === id)) {
        setFocus(id, next.from, next.to);
        openRoll();
      }
    });
  });
})();
