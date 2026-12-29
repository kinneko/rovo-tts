# rovo-tts

Tiny Japanese TTS for ESP32-S3. Pure C vocal-tract synthesis with no neural model: kana + accent marks in, robot voice out.

声道の形を計算して声を作る、ESP32-S3向けの極小日本語TTSです。C言語だけで書かれ、学習済みモデルは要りません。
かな+アクセント記号を入力すると、ロボットらしい声で話します。声は女声と男声の2種類です。

[![デモ動画 (YouTube)](https://img.youtube.com/vi/MjMHj7ShfpY/hqdefault.jpg)](https://www.youtube.com/watch?v=MjMHj7ShfpY)

デモ動画: https://www.youtube.com/watch?v=MjMHj7ShfpY (女声と男声の両方が入っています)

- 出力: 24kHz・16bit・モノラル
- リアルタイム生成: 録音や作り置きの波形は使わず、話すたびにその場で計算
- 速度: ESP32-S3 (240MHz) で、音声1秒あたり約0.2秒 (ATOM S3Rで実測)
- 大きさ: 音声合成の本体は約10KB (コード+定数。標準の数学関数を除く)。デモ全体は約356KB
- 作業メモリ: 約5.5KB (`rovo_t`)。PSRAM不要
- 漢字は読めません。人の声のような自然さはありません

## 試す (ATOM S3R + ATOMIC ECHO BASE)

ESP-IDF v6.1 で確認しています。

```
. $IDF_PATH/export.sh
tools/flash.sh /dev/ttyACM0
```

ポートが出ないときは、リセットボタンを約2秒長押しし、緑のLEDが光ったら離します。
`idf.py flash` でも書き込めますが、自動で起動しないことがあります。そのときはリセットボタンを短く押してください。

画面はGC9107搭載のATOM S3Rに対応しています。M5Stackの製品ページによると、2026年5月14日に画面部品がST7735へ変わっています。
ST7735の個体では動作を確認しておらず、正しく表示されない可能性があります(音声には影響しません)。

起動するとロボットの顔と「ボタンを押して！」の吹き出しが出ます。
画面(ボタン)を1回押すと1つ話します。同じ文を女声、男声の順に話してから次の文へ進み、20文の最後まで行くと最初に戻ります。
話している間は声の大きさに合わせて口が動き、ボタンには反応しません。待っている間は、ときどきまばたきします。

### サンプル文を変える

`tools/samples.txt` に「吹き出しの文|読み」を1行ずつ書き (`/` で改行)、画像を作り直してから書き込みます。Pillowと日本語フォントが必要です。

```
FONT=/path/to/font.ttf python tools/make_assets.py preview.png
```

`preview.png` は確認用の一覧画像です。顔の形や色は `tools/make_assets.py` で変えられます。

### PCから話させる

`idf.py -p /dev/ttyACM0 monitor` か、付属のツール (pyserialが必要) で文を送ります。

```
python tools/rovo_serial.py /dev/ttyACM0 "こんにちわ。ろぼ'っとです。"
python tools/rovo_serial.py /dev/ttyACM0 ":vol 70"
python tools/rovo_serial.py /dev/ttyACM0 :bench
python tools/rovo_serial.py /dev/ttyACM0 "こんにちわ。" out.wav   # 実機で合成した波形をPCに保存
```

使える命令:

- `:voice f` 女声 (起動時の声)、`:voice m` 男声。声の高さはその声の標準に戻る
- `:f0 215` 声の高さ (Hz、40〜400。標準は女声215、男声88)
- `:speed 1.0` 話す速さ (0.4〜3)
- `:accent 1.0` 抑揚の強さ (0〜3)
- `:natural 1.0` 声のゆらぎなどの自然さ (0〜2)
- `:vol 50` 音量 (0〜100)
- `:reset` 声の設定を元に戻す
- `:next` 次のサンプルを話す (ボタンを1回押すのと同じ)
- `:bench` 速度を測る
- `:info` 音声出力と画面の状態、画面部品のID (GC9107は `009107`)、メモリの空きを表示
- `:help` 使い方を表示

ほかのボードでは `idf.py menuconfig` の「rovo-tts demo」で音声出力とピンを選びます。
MAX98357AなどのI2Sアンプ用の設定もありますが、実機では未確認です。

## リアルタイム生成のしくみ

デモに入っているのは、サンプル文の読み (かなとアクセント記号) と、顔と吹き出しの画像だけです。音声データは入っていません。

1. 文を解析し、音の並びと声の高さを決める (約0.3ミリ秒)
2. 音声を10ミリ秒分ずつ計算し、できた分から順に再生する (10ミリ秒分の計算は最大約2.4ミリ秒)
3. 文の終わりまで、計算と再生を並行して続ける

全文の完成を待たないので、すぐに話し始めます。口の動きも、計算した音の大きさからその場で決めています。
時間は、ATOM S3R (240MHz) でサンプル文を話したときの実測です。

## 入力の書き方

- `'` アクセント核 (直前の音のあとで声が下がる)
- `/` アクセント句の境界
- `、` `。` ポーズ、 `?` 疑問
- 助詞は発音どおりに書く: 「は」→「わ」、「へ」→「え」、「を」→「お」または「を」

例: `めがねを/ふくぬ'のを/さがしている。`

### 漢字の文から読みを作る

`tools/yomi.py` は、漢字かな交じりの文を上の書き方に変換します。PCで動かすもので、[pyopenjtalk](https://github.com/r9y9/pyopenjtalk) が必要です。1文ごとに1行で出力します。

```
pip install pyopenjtalk
python tools/yomi.py "今日はいい天気ですね。充電が終わりました。"
# きょ'ーわ/いい/て'んきですね。
# じゅーでんが/おわりま'した。
```

読みやアクセントは間違うことがあります。その場合は、出力を手で直してください。

## PCで試す

```
make -C host
./host/rovo "こんにちわ。ろぼ'っとです。" out.wav      # 男声
./host/rovo -f "こんにちわ。ろぼ'っとです。" out.wav   # 女声
```

## ほかの環境

音声合成の本体 (`components/rovo_tts`) は標準のC言語だけで書いてあり、ESP32-S3専用ではありません。
動作を確認したのは、ESP32-S3 (ATOM S3R) と Linux (64bit ARM) です。以下はどれも未確認で、見込みです。

- ESP32 (初代)、ESP32-P4: 小数計算の回路 (FPU) があるので、リアルタイムで話せる見込み
- ESP32-S2、C3、C6: FPUがないので、リアルタイムは難しい見込み
- Mac: `make -C host` でビルドできる見込み
- Windows: WSLの利用を推奨。Windows用にビルドした場合は、かなの文字コード (UTF-8) の変換が必要

`main/` のデモはESP32-S3用です。ほかのチップでは、`components/rovo_tts` を自分のプログラムに入れて使ってください。

## 自分のプログラムで使う

`components/rovo_tts` をコピーして使います。

```c
#include "rovo_tts.h"
static rovo_t tts;
int16_t buf[240];
int n;
rovo_set_voice(&tts, ROVO_FEMALE);   /* 男声は ROVO_MALE */
if (rovo_set_text(&tts, "こんにちわ。") >= 0)
    while ((n = rovo_render(&tts, buf, 240)) > 0) play(buf, n);
```

`rovo_set_text` の前に `f0_base` (声の高さHz)、`speed`、`accent`、`natural` を変えられます。
`rovo_set_text` は内部で共有の領域を使うので、複数のタスクから同時に呼ばないでください。

## ファイル構成

- `components/rovo_tts/` 音声合成の本体
- `main/` ATOM S3R用のデモ (画面、音声出力、シリアル操作)
- `host/` PC版
- `tools/` 書き込み、通信、画像作成のツール

## 出典

- 母音の形の初期値: Arai (2007) の日本語5母音の声道模型
- 男声の調整に使った音声: HTS Voice "NIT ATR503 M001" (名古屋工業大学、CC BY 3.0)
- 女声の調整に使った音声: HTS Voice "Mei" (Copyright (c) 2009-2013 Nagoya Institute of Technology、MMDAgent Project Team、[CC BY 3.0](https://creativecommons.org/licenses/by/3.0/))
- 自動調整の文: ITAコーパス (パブリックドメイン)。聞き取りやすさの判定に音声認識モデル Whisper base を使用
  (モデルや音声は、このリポジトリに含みません)
- 高さの制御: 藤崎モデル
- 吹き出しの文字: BIZ UDPゴシック (SIL OFL 1.1) を画像にしたもの
- ATOM S3Rのピンと配線: M5Stackの[製品ページ](https://docs.m5stack.com/en/core/AtomS3R)と[回路図](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/680/Sch_M5_AtomS3R_V1B_v0.4.1.pdf)
- 画面の初期化値 (`main/gc9107_init.h`): Espressif の [esp_lcd_gc9107](https://components.espressif.com/components/espressif/esp_lcd_gc9107) 部品 (Apache-2.0。全文は `licenses/Apache-2.0.txt`)。
  階調 (F0h、F1h) は送らず、GC9107本体の初期値を使用
- 画面の命令: GalaxyCore [GC9107 データシート](https://www.buydisplay.com/download/ic/GC9107.pdf)
- バックライトの設定値: TI [LP5562 データシート](https://www.ti.com/lit/ds/symlink/lp5562.pdf)
- ES8311の設定値: Espressif の es8311 部品 (Apache-2.0) を参考にした

## ライセンス

MIT License。`LICENSE` を参照してください。`main/gc9107_init.h` だけは Apache-2.0 です。
