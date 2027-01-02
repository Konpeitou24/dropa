"use strict";

// 音のファイル(WAV / MP3 / FLAC / OGG)を、曲へ渡せる 48kHz の生の波形にする。本体とドラムの画面で使う。
// 読めなければ投げる。長すぎる時は null
const kMaxSampleSeconds = 30;

async function decodeSample(file) {
  const decoder = new OfflineAudioContext(2, 1, 48000);
  const buffer = await decoder.decodeAudioData(await file.arrayBuffer());
  if (!buffer.length || buffer.duration > kMaxSampleSeconds) return null;
  const channels = Math.min(2, buffer.numberOfChannels);
  const data = new Float32Array(buffer.length * channels);
  for (let c = 0; c < channels; c++) {
    const source = buffer.getChannelData(c);
    for (let i = 0; i < source.length; i++) data[i * channels + c] = source[i];
  }
  return { name: file.name, rate: buffer.sampleRate, channels, pcm: base64Of(new Uint8Array(data.buffer)) };
}

function base64Of(bytes) {
  let text = "";
  for (let i = 0; i < bytes.length; i += 0x8000) text += String.fromCharCode(...bytes.subarray(i, i + 0x8000));
  return btoa(text);
}
