# Dropa

Drop A Wave。Windows 向けの自作 DAW(開発中)。

## ビルド
Visual Studio 2022(C++ によるデスクトップ開発)が必要です。`build.bat` を実行すると、
必要なライブラリを `third_party/` に取得してビルドし、起動します。

`watch.bat` を起動しておくと、`build.request` というファイルができるたびに自動でビルドします。

## 構成
| フォルダ | 役割 |
|---|---|
| src/core | 曲のデータと `.dropa` の読み書き(OS・画面に依存しない) |
| src/viewmodel | 画面からの命令の処理 |
| src/view | WebView2 とウィンドウ |
| src/platform | Windows 固有の処理 |
| ui | 画面(HTML / CSS / JavaScript) |
| tests | core と viewmodel のテスト |

## .dropa
中身は zip です。`project.json`(名前・BPM・トラック)が入り、今後の音声なども同じ中に追加します。
開くと作業フォルダに展開して編集し、操作が2秒止まると自動で保存します(Ctrl+S でも保存)。

## 使用ライブラリ
WebView2 SDK、[miniz](https://github.com/richgel999/miniz)、[nlohmann/json](https://github.com/nlohmann/json)
