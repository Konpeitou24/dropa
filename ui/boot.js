"use strict";

// すべてのスクリプトを読み込んでから、C++ 側へ準備完了を知らせる
send("window ready");
send({ type: "ready" });
send({ type: "setMetronome", on: load("metronome", true) });
if (updateAuto) sendUpdateCheck();
