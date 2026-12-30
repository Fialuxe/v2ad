# 直す人へ

## 診断の間違いを直す

AviUtl2 がなくても直せます。

1. 報告に貼られた数行を `test/core_test.cpp` に足し、テストが失敗することを確かめる。
2. `src/core.h` を直す。
3. Pull Request を送る。テストとビルドは自動で走る。

```powershell
.\build.ps1 -Zig C:\path\to\zig.exe   # Zig 0.17.1。テストに通ったときだけ build/ に出力する
```

| 場所 | 中身 |
|---|---|
| `src/core.h` | `.aup2` の解析、診断、修復。AviUtl2 に依存しない |
| `src/plugin.cpp` | AviUtl2 とのやりとりと画面 |
| `test/` | テスト。`saved_by_2.1.24.aup2` は AviUtl2 が保存したもの（作品の場所だけ書き換え） |
| `tools/` | 紹介動画を作るスクリプト |

## 不具合を放置しない

- 報告には自動で `bug` が付く。要望や質問なら外す。
- 14 日を過ぎた `bug` があると `stalled-bugs` が失敗し、README の印が赤くなる。毎週と、Issue が動いたときに調べる。
- すぐ直せないときは、避け方と、直せない理由を Issue に書く。
- 閉じるのは、直した版を公開したとき、不具合ではなかったとき、直さないと決めて理由を書いたとき。
- 60 日動きのない公開リポジトリでは、GitHub が毎週の確認を止める。止まったら Actions の画面で有効に戻す。

## 直す順番

1. AviUtl2 が落ちる、作品を失う
2. 足りないのに「問題なし」と言う
3. それ以外は、報告の「どこで止まりましたか」が多い順

再現できる 1 と 2 が残っている間は、機能を足さない。直したら、ほかの変更を待たずに版を出す。

足りないものがすぐ分かるようになると、次に時間がかかるのは相手の返事待ち、その次は見た目の確認になる。版を出す前に最近の報告 10 件を見て、いちばん多い所に効かない要望は見送る。

機能を消すのは、AviUtl2 本体が同じことをするようになったときか、同じ機能の誤診を 2 回直してもまた間違えたとき。

## 版を出す

1. AviUtl2 で「調べる → 直す → 開いて確かめる → もう一度調べる」を通す。
2. 編集してから「開いている作品を調べる」を押し、閉じるときに保存を聞かれることを確かめる。
3. 新しい AviUtl2 で作品を保存し、`test/` の見本と形式が変わっていないか見る。確かめたら `core.h` の `TESTED_HOST` を上げる。
4. `core.h` の `V2AD_VERSION` と `package.ini` の版を変え、同じ番号のタグ（`v0.1.0` など）を push する。
5. 下書きのリリースができるので、内容を見て公開する。

落ちる版を出してしまったら、先に配布を止める。

```powershell
gh release delete-asset v0.1.0 ReceiveCheck.au2pkg.zip
```

そのあと前の版の中身に戻し、番号を上げて出す。

## 紹介動画を作り直す

opentype.js 1.3.4、mp4-muxer 5.2.1、Microsoft Edge と、Google Fonts の Dela Gothic One、Zen Kaku Gothic New（Black、Bold）、Yuji Syuku が必要です。

```powershell
node tools/teaser.mjs <opentype.js> <フォントのフォルダ>
node tools/video.mjs <mp4-muxer.mjs> <作業フォルダ>
```

## 引き継ぐ

更新が止まっていたら、フォークして続けて構いません。
