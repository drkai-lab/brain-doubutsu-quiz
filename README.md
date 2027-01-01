# どうぶつクイズ for SHARP Brain

SHARP Brain（PW-SH5 / PW-SH5-R）の追加コンテンツとして動く、**1〜3歳向け**の動物クイズです。
画面いっぱいに大きな動物が左右に2匹出て、「いぬはどっち？」と聞かれます。
動物はイラストだけでなく、パブリックドメイン／CC0の写真39枚（[出典](PHOTO_CREDITS.md)）も多く使っていて、問題ごとに写真が変わります。
合っている方をタップすると大きな赤い○と「ピンポーン」、違う方だと大きな青い×と「ブブー」が鳴ります。

![問題画面](preview/question.png)

| 正解 | 不正解 | 終了画面 |
|---|---|---|
| ![正解](preview/maru.png) | ![不正解](preview/batsu.png) | ![終了画面](preview/end.png) |

## あそびかた

- 全画面（854×480）表示です。画面の左半分・右半分のどこを押しても判定するので、小さい子でも押しやすい作りです。
- 動物は12種（いぬ・ねこ・ぞう・らいおん・ぱんだ・うさぎ・ぶた・かえる・くま・ぺんぎん・きりん・さる）。
- 問題の動物と正解の左右は毎回ランダムで、10問出ます。
- 10問終わると大きな「さいしょから？」ボタンが出て、タップで再スタートできます。
- 答えたあとは5秒間、次の問題がグレーアウトして回答できません（連打防止）。
- 終了は右上の×ボタンです。

## ダウンロードと入れかた

[Releases](../../releases) から `brain-doubutsu-quiz-pwsh5.zip` をダウンロードしてください。

1. ZIPを展開します（フォルダ名はUTF-8で入っているので文字化けしません）。
2. 中の「アプリ」フォルダを、microSDカード（または本体メモリー）のいちばん上にコピーします。
   すでに「アプリ」フォルダがある場合は、その中に「どうぶつクイズ」フォルダを入れてください。
3. 横画面の状態で、ホーム → アクセサリー → 追加コンテンツ → 追加アプリ・動画 →
   カード（または本体）→ どうぶつクイズ → 決定、で起動します。

音が鳴るので、本体の音量を上げておいてください。

## 注意

- SHARP公式のコンテンツではありません。自己責任でお使いください。
- PW-SH5は非公式アプリにプロテクトが掛かっているため、起動用に
  [exeopener](https://github.com/brain-hackers/buildbrain)（MIT License,
  Copyright (c) 2022 Chiharu Shirasaka）を `AppMain.exe` として同梱しています。
  アプリ本体は `AppMain_.exe` です。
- 万一フリーズした場合は本体裏のリセットボタンを押してください。
- 動作確認は描画・ロジックをホスト側で行っています。実機での動作報告を歓迎します。

## ビルド

[CeGCC](https://github.com/brain-hackers/cegcc-build)（arm-mingw32ce-gcc）が必要です。

```sh
make            # build/AppMain_.exe をビルド
make preview    # ホストで描画プレビュー（preview/*.ppm）とロジックテスト
make zip        # 配布ZIPを作成（日本語フォルダ名の文字化け防止にUTF-8フラグ付き）
```

- 描画は自前のソフトウェアラスタライザです。イラストの動物と○×はコードで描き、写真39枚は192×192に縮小して埋め込んでいます（`tools/make_photos.py` で再生成可能）。
- 日本語の文字は埋め込みグリフ（Noto Sans CJK JP Bold由来、SIL Open Font License 1.1）で描くため、本体のフォントに依存しません。
- 音（ピンポーン／ブブー）は合成したWAVを埋め込んでいます。
- 依存DLLは COREDLL.dll のみです。グリフと音の生成は `tools/make_assets.py` です。

## ライセンス

MIT License（Copyright (c) 2027 AppWizz Kai）。詳細は [LICENSE](LICENSE) を見てください。
同梱の exeopener は [third_party/exeopener-LICENSE.txt](third_party/exeopener-LICENSE.txt) のとおり MIT License です。
