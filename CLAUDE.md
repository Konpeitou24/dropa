# Dropa — 作業の引き継ぎメモ(Claude 用)

設計の方針と仕組みは `設計メモ.md` と `README.md` を先に読む。ここには進め方だけを書く。

## 返事の仕方
- ふつうの「です・ます」で、短く。一度に全部出さない。
- 会話にコードを載せる時は、先に許可を取る。
- 実装はすべて Claude が行い、テスト・ビルド・PC への反映まで済ませる。工夫した点を一言添える。
- 不具合は指摘された所だけを直す。仕様どおりなら、直す前にそう伝える。
- 見た目と動きにこだわる(短くキレよく。素の部品を残さない。アイコンは自作 SVG)。ポップアップはできるだけ避ける。
- 画面は大きさを変えて確かめる(1920×1080 / 1366×768 / 1280×720 / 幅480)。数 px の余分なスクロールを残さない。

## ブランチと担当(1チャット = 1ブランチ = PC の1フォルダー)
| ブランチ | 担当 | PC のフォルダー |
|---|---|---|
| `main` | 利用者が確認した版だけ(公開の版) | ― |
| `develop` | 両方の作業をまとめた版(テストと PC のビルドが通ったもの) | ― |
| `ui` | 画面(音源の一覧、トラックの種類、見た目)、先読みレンダリング(`src/core/Lookahead.*` と Player の先読み部分) | `C:\pg\ws\Dropa` |
| `audio` | 音の処理(トラックごとの音作り、VST3、内蔵音源) | `C:\pg\ws\Dropa-thread-B` |

- 担当のブランチだけに commit / push する。`Dropa-thread-B` のビルドは `Dropa-thread-B.exe` になる。
- 相手の担当のファイルは直さない。共有しやすいファイル(`ui/index.html`、`ui/lang.ja.js`、`build.bat`、`src/viewmodel/`、
  `src/core/Project.*`、`tests/viewmodel_test.cpp`)は、必要な分だけ小さく足す。
- `Dropa-thread-B` のビルドは、終わっても自動で開かない(どちらの画面か分からなくなるため)。
- **区切りの合図(音の担当)**: テストと PC のビルドが通って一区切りついたら、`audio` → `develop` の Pull Request を作る。
  本文に「変更」「確認」(未確認の点も)「確認してほしいこと」を書く。開いている間は、途中の分を `audio` に push しない
  (PR の中身が変わるため)。直しを頼まれた時は、直して同じ PR に push する。
- **まとめ(画面の担当)**: 依頼を受けるたび、最初に開いている PR を確認する
  (`gh api 'repos/Konpeitou24/dropa/pulls?state=open'`)。本文と差分を見て、取り込むかを判断する(利用者の確認は待たない)。
  取り込む時は PR の内容を `ui` にマージし、テストして `C:\pg\ws\Dropa` でビルドする。通ったら `ui` を `develop` に
  取り込んで両方 push する(GitHub 側で PR は自動で Merged になる)。テストとビルドが通らない、または直しが要る時は
  `develop` に触らず、PR にコメントして利用者にも伝える。
- `develop` が進んだら、音の担当は `git merge origin/develop` して自分のフォルダーへ反映し直す。
- `develop` → `main` は、利用者が確認して「main に上げて」と言った時だけ。`ui` と `audio` は `develop` を元にする。
- 始める時は `git fetch` してから。PC のフォルダーは git ではないので、リポジトリが正。

## テスト
- 画面: `cd tests/ui && npm test`(C++ の代わりに `harness.js` が受ける)
- C++: core と viewmodel は g++ でも通る。`tests/viewmodel_test.cpp src/core/*.cpp src/viewmodel/*.cpp` に miniz と nlohmann/json を足して実行する。
  `src/platform` と `src/view` は PC でしかコンパイルできない。
- 1ファイルは 600 行まで(テストで確認)。

## PC への反映
1. commit してから、変わったファイルだけを PC の担当フォルダーへ書く。上書きの前に PC 側の今の中身を取り、
   直前の commit と同じことを確かめる(違えば利用者が直した可能性があるので止まる)。
2. 一緒に `build.request` を書く。`watch.bat` が Dropa を閉じてビルドし、`build.result`(0 = 成功)と `build.log` が残る。
3. `bin\logs\error.log` に新しいエラーが無いか見る。

- 黒い画面(watch)の文字を選択していると、ビルドが途中で止まる。閉じて `watch.bat` を開き直してもらう。
- PC の `.github` は書き換えられない。消せないファイルは `_to_delete/` へ移して利用者に伝える。
- 新しいフォルダーでは `watch.bat` を利用者に開いてもらう(初回はライブラリの取得で数分かかる)。
