// タップテンポ。叩いた間隔から BPM を出す。キーには割り当てない(思わぬ所で効かないように)
(() => {
  const button = $("tap");
  const WAIT = 2000;   // これだけ間が空いたら数え直す(30 BPM より遅くは測らない)
  const KEEP = 8;      // 直近の何回分から出すか
  let taps = [];
  let timer = 0;
  let bpm = 0;         // まだ確定していない値。0 なら無し

  // 全部の打点に直線を当てて間隔を出す(最初と最後だけを見るより、手のばらつきに強い)
  const interval = (times) => {
    const middle = (times.length - 1) / 2;
    let top = 0, bottom = 0;
    times.forEach((time, i) => { top += (i - middle) * time; bottom += (i - middle) ** 2; });
    return top / bottom;
  };

  // 打ち終わり。ここで初めて元に戻すの1回分にする
  const finish = () => {
    clearTimeout(timer);
    taps = [];
    button.classList.remove("counting");
    if (bpm) send({ type: "setBpm", bpm });
    bpm = 0;
  };

  const tap = () => {
    if (document.body.classList.contains("recording")) return;
    const now = performance.now();
    if (taps.length >= 2) {
      // 急に速さを変えた時は、古い打点を捨ててすぐ追い付く
      const ratio = (now - taps.at(-1)) / interval(taps);
      if (ratio < 0.65 || ratio > 1.55) taps = [taps.at(-1)];
    }
    taps.push(now);
    taps = taps.slice(-KEEP);
    clearTimeout(timer);
    timer = setTimeout(finish, WAIT);
    // 鳴り直しの合図(光と、残り時間の線)
    button.classList.remove("counting");
    void button.offsetWidth;
    button.classList.add("counting");
    if (taps.length < 2) return;
    bpm = Math.min(999, Math.max(20, Math.round(60000 / interval(taps))));
    $("bpm").value = bpm;
    send({ type: "setBpm", bpm, commit: false });
  };

  button.addEventListener("pointerdown", (event) => {
    event.preventDefault();  // フォーカスを取らない(Space が打点にならない)
    if (event.button === 0) tap();
  });
  // ほかの操作を始めたら、その前に確定する
  const other = (event) => { if (timer && taps.length && !button.contains(event.target)) finish(); };
  document.addEventListener("pointerdown", other, true);
  document.addEventListener("keydown", other, true);
})();
