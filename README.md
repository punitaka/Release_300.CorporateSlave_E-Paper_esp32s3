# 【社畜パトランプ最新作】部屋の空気モニター + メールアラート(E-Paper 版)

[![Arduino](https://img.shields.io/badge/Arduino-ESP32--S3-00979D?logo=arduino&logoColor=white)](https://docs.espressif.com/projects/arduino-esp32/en/latest/)
[![Microsoft Graph](https://img.shields.io/badge/Microsoft_Graph-Mail.Read-0078D4?logo=microsoft&logoColor=white)](https://learn.microsoft.com/graph/)
[![License: MIT](https://img.shields.io/badge/License-MIT-yellow.svg)](LICENSE)
[![YouTube](https://img.shields.io/badge/YouTube-制作動画-FF0000?logo=youtube&logoColor=white)](https://youtu.be/g6GiUd_0dvk)

> **部屋の空気を見える化し、大事なメールを、目と耳で気づけるようにする。**
>
> 本リポジトリは、CrowPanel ESP32 E-Paper 5.79インチに、部屋の CO2・気温・湿度を表示し、Exchange Online に新着メールが届くと、画像・ブザー・LED で知らせるプログラムです。

<p align="center">
  <a href="https://youtu.be/g6GiUd_0dvk">
    <img src="https://img.youtube.com/vi/g6GiUd_0dvk/maxresdefault.jpg" alt="【ESP32】5.79インチE-Paperで「CO2モニター＆緊急メール通知機」を自作！｜社畜パトランプ最新作" width="720">
  </a>
</p>

<p align="center"><strong>画像をクリックすると、制作動画を再生します。</strong><br>
【ESP32】5.79インチE-Paperで「CO2モニター＆緊急メール通知機」を自作！｜社畜パトランプ最新作</p>

> **作成中です。** 連続運転の検証と、センサーの校正のあとに、内容を確定します。

## 制作動画

制作の過程と、実機の動作は、以下の動画で紹介しています。

[**【ESP32】5.79インチE-Paperで「CO2モニター＆緊急メール通知機」を自作！｜社畜パトランプ最新作**](https://youtu.be/g6GiUd_0dvk)

CrowPanel の E-Paper(電子ペーパー)に、**部屋の CO2・気温・湿度**を表示し、**新しいメールが届くと、画像・ブザー・LED で知らせる**装置です。

## 1. できること

**通常の画面**(5分ごとに更新)
- 左: 日付と時刻、CO2、気温、湿度
- 右: CO2 の棒グラフ(1本 = 10分の平均、約2時間半ぶん)
- 右上: 空気の状態を、アスキーアートで表示
  - 800ppm 未満: 快適 / 800〜1000ppm: 注意 / 1000ppm 以上: 換気
- 1000ppm 以上のときは、CO2 の行が、黒ベタ(白抜き文字)になる

**メールのアラート**
- 5分ごとに、新着メールを確認する(メールは、既読にしない)
- 新着があると、右側に画像を出し、ブザーのメロディ(42秒)と、LED の赤青の交互点滅を始める
- **EXIT ボタン**を押すと、止まって、通常の画面に戻る(押さなくても、画面と LED は、15分で止まる)

**通信エラーの通知**
- Wi-Fi の切断が2分続くか、メール確認が2回続けて失敗すると、右上に「通信エラー(メール確認できません)」と表示する
- 赤の LED が、1秒ごとに、ゆっくり点滅する(ブザーは鳴らない)。EXIT ボタンで、点滅だけを止められる
- 復帰すると、自動で、通常の表示に戻る

## 2. 前提

- メールのサーバーは、**Exchange Online(Microsoft 365)**を使っている前提です。新着の確認には、Microsoft Graph API を使います。
- この資料では、**Exchange 側の設定の詳細は、扱いません**。
- Gmail など、ほかのメールサービスには、**対応していません**。
- メール確認を使わなくても、CO2 などの表示と、ブザー・LED・ボタンの動作は、確認できます。

## 3. 必要なもの

| 部品 | 用途 | 備考 |
| :--- | :--- | :--- |
| CrowPanel ESP32 E-Paper 5.79インチ(Elecrow、型番 DIS08792E) | 本体と画面 | ESP32-S3-WROOM-1-N8R8、白黒、792×272、タッチなし |
| Grove CO2 & 温度 & 湿度センサー(SCD30、Seeed Studio) | 部屋の状態の測定 | I2C。アドレスは 0x61 |
| パッシブブザーのモジュール(3ピン: GND、IO、VCC) | アラートの音 | 9012 トランジスタの駆動。IO が **LOW** で鳴る。3.3〜5V |
| 2色 LED(赤青、3本足、共通カソード) | アラートの光 | 中央の足が GND |
| 抵抗 220Ω × 2 | LED 用 | 赤と青の、それぞれに1本 |
| ジャンパー線、ブレッドボード | 試験の配線 | 仕上げは、ユニバーサル基板に、はんだ付け |
| USB Type-C ケーブル | 書き込みと電源 | **データ通信ができるもの**(充電専用は、書き込めない) |

## 4. 作る前の準備(パソコン側)

### 4-1. Arduino IDE
1. Arduino IDE(2.x)をインストールする。
2. 「ボードマネージャ」で、**esp32(Espressif Systems)**をインストールする。確認した版: **3.3.3**(このプログラムは 3.x 用です。2.x ではビルドできません)

### 4-2. ライブラリ(ライブラリマネージャで、インストール)
| ライブラリ | 確認した版 |
| :--- | :--- |
| Sensirion I2C SCD30(依存の Sensirion Core も、いっしょに) | 1.1.1 / Core 0.7.3 |
| ArduinoJson(作者: Benoit Blanchon) | 7.4.3 |

### 4-3. ボードの設定(「ツール」メニュー。すべて)
| 項目 | 値 |
| :--- | :--- |
| ボード | ESP32S3 Dev Module |
| USB CDC On Boot | Disabled |
| CPU Frequency | 240MHz (WiFi) |
| Core Debug Level | None |
| USB DFU On Boot | Disabled |
| Erase All Flash Before Sketch Upload | Disabled |
| Events Run On | Core 1 |
| Flash Mode | QIO 80MHz |
| Flash Size | 8MB (64Mb) |
| JTAG Adapter | Disabled |
| Arduino Runs On | Core 1 |
| USB Firmware MSC On Boot | Disabled |
| Partition Scheme | Huge APP (3MB No OTA/1MB SPIFFS) |
| PSRAM | OPI PSRAM |
| Upload Mode | UART0 / Hardware CDC |
| **Upload Speed** | **115200** |
| USB Mode | Hardware CDC and JTAG |
| Zigbee Mode | Disabled |
| ポート | 接続したポート |

> **Upload Speed は、115200 にしてください。** 512000 では、書き込みの途中で、失敗しました(原因は、断定できていません)。
> 設定が元に戻ることがあります。**新しいスケッチを開いたら、毎回、この一覧と見比べて**ください。

### 4-4. 書き込みの手順
1. USB で、基板と、パソコンをつなぐ。
2. 「ツール」→「ポート」で、増えたポートを選ぶ。
3. 「検証(✓)」でビルドし、「書き込み(→)」で書き込む。
4. 接続できないときは、**BOOT ボタンを押したまま RESET を押して離し、そのあと BOOT を離して**、もう一度、書き込む。
5. シリアルモニタは、**115200bps**。

## 5. Elecrow の公式ドライバーを、コピーする

E-Paper の表示には、Elecrow の公式ドライバーを使います。**ライセンスの表記がない**ため、**このリポジトリには、含めていません**。

1. Elecrow の公式リポジトリから、ダウンロードする(「Code」→「Download ZIP」)
   <https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792>
2. `example/arduino/Examples/5.79_partial_refresh/` から、次の**7ファイル**を、**変更せずに**、`room_monitor/` フォルダに、コピーする。
   `EPD.cpp`、`EPD.h`、`EPD_Init.cpp`、`EPD_Init.h`、`EPDfont.h`、`spi.cpp`、`spi.h`
3. **ファイルは、編集しません。** 画面の向きなどは、スケッチの側で、指定しています。

## 6. 配線

基板の背面に、**2×10のメスのソケット**があります。印字の表の、**行1が、IO8 と IO3**です。

**省略なしの表(10行すべて)**

```text
行    A列                            B列
 1    IO8   (使わない)               IO3   (使わない)
 2    IO14  ← SCD30 SDA(白)          IO9   ← SCD30 SCL(黄)
 3    IO16  (使わない)               IO15  (使わない)
 4    IO18  ← ブザーの IO            IO17  ← LED(赤、220Ω経由)
 5    IO20  (使わない・USB)          IO19  (使わない・USB)
 6    IO38  (使わない)               IO21  ← LED(青、220Ω経由)
 7    3V3   ← SCD30 の VCC           GND   (使わない)
 8    3V3   ← ブザーの VCC           GND   (使わない)
 9    3V3   (使わない)               GND   ← ブザーと LED の GND
10    3V3   (使わない)               GND   ← SCD30 の GND
```

**注意**
- **1〜6行目は、A列も B列も、GPIO(信号)**です。**3V3 と GND は、7〜10行目だけ**です。
- **5行目(IO19、IO20)は、USB の信号線**なので、何も、つなぎません。
- **3V3 と GND は、隣り合っています。** 配線の作業は、**USB とバッテリーを外して**行い、電源を入れる前に、ショートがないことを確認してください。
- 画面を手前に向けて、GPIO の側を下にして立てたとき、行1は**左端**、電源の行(7〜10行目)は**右端**です。
- LED の色は、部品の向きで決まります。色が逆の場合は、`room_monitor.ino` の `LED_RED_PIN` と `LED_BLUE_PIN` を入れ替えてください。
- 確認ボタンは、基板の **EXIT ボタン**(GPIO1)です。追加の配線は、いりません。

## 7. 動作確認を、順番に進める

いきなり、完成版を動かさずに、**1つずつ、確認します**。うまくいかないときに、原因を、見つけやすくなります。

| 順番 | スケッチ | 確認すること | 成功の目安 |
| :--- | :--- | :--- | :--- |
| 1 | 公式サンプル `5.79_Global_refresh` | 書き込みと、画面の表示 | 画像が出て、約5秒後に、白く消える |
| 2 | `buzzer_test/` | ブザー | 3秒の無音のあと、音が鳴る。停止中は、無音 |
| 3 | `scd30_test/` | センサー | シリアルモニタに、CO2・気温・湿度が、出る |
| 4 | `button_test/` | 基板のボタン | 押すと、ボタンの名前が出る |
| 5 | `hw_test/` | ブザー、LED、EXIT ボタン | 起動のとき、LED が2色で順に光り、ブザーが鳴る |
| 6 | `room_monitor/` | 完成版 | 第8章 |

2〜5は、Elecrow のドライバーがなくても、動きます。

## 8. 完成版 `room_monitor` を動かす

### 8-1. `secrets.h` を作る
1. `room_monitor/secrets.h.example` をコピーして、**`secrets.h`** という名前にする。
2. `YOUR_...` を、ご自分の値に書き換える。

| 名前 | 内容 |
| :--- | :--- |
| `WIFI_SSID`、`WIFI_PASSWORD` | Wi-Fi(**2.4GHz**) |
| `ENTRA_TENANT_ID`、`ENTRA_CLIENT_ID`、`ENTRA_CLIENT_SECRET`、`MAILBOX_ADDRESS` | メール確認用(**使わないなら、`YOUR_...` のまま**。メール確認だけが無効になる) |

> `secrets.h` は、`.gitignore` で、Git に含めない設定です。**値を、画像や動画に、出さないでください。**

### 8-2. ビルドして、書き込む
第4章の設定で、`room_monitor/room_monitor.ino` を書き込みます。

### 8-3. 起動したときの動き
1. 画面が、約4秒かけて、消える。
2. Wi-Fi に接続して、時刻を合わせる。
3. ブザーと LED が、3秒、動く(配線の確認です)。
4. 約30秒後に、**最初の画面**が出る。そのあと、**毎時 0、5、10…分**に、更新する。
5. メール確認は、起動の約20秒後に、最初の確認をして、その後は、5分ごと。

### 8-4. 試験(メールが来なくても、アラートを試せる)
シリアルモニタで、次の文字を送信します。
- **`a`**: アラートを開始する(画面、ブザー、LED)
- **`n`**: アラートを解除する

## 9. 仕組みの概要

- **画面の更新は、全画面更新のみ**です(約2秒、画面が点滅)。部分更新は、前の画像が、うっすら残るため、使っていません。
- アラートの画面に出入りするとき、などは、**先に白で、全画面を消して**から、表示します(跡を減らすためです)。
- ブザーと LED は、**別のタスク**で動かしています。画面の更新で、止まりません。
- 日本語の文字は、**フォントから、必要な文字だけを、ビットマップにして**、プログラムに入れています。

## 10. つまずきやすい点

| 症状 | 原因と対策 |
| :--- | :--- |
| 書き込みの途中で、失敗する | Upload Speed を **115200** にする。ケーブルを、データ通信ができるものに、替える。BOOT を押しながら、RESET |
| センサーが、見つからない | 配線の穴(表の行と列)を、確認する。起動直後は、数分、応答しないことがあった(原因は、未確認) |
| ブザーや LED が、反応しない | **穴の位置の、取り違え**が、多い。表の行と列を、数え直す |
| LED が、ずっと光る | 信号の線が、**3V3 の穴**に、差さっていないか |
| 配線した直後に、電源が落ちる、熱くなる | 3V3 と GND の、ショートを疑う。すぐに、電源を外す |
| USB を抜いても、止まらない | バッテリーをつないでいる場合は、バッテリーで動き続ける。再起動は RESET ボタン |

## 11. 文言や画像を変える

Python と Pillow が必要です。

- **文言**: `tools/ui_text.txt` に、日本語の文言を書き、`python tools/make_jp_font.py` を実行する(Windows の Noto Sans JP を使う)。
- **アラートの画像**: `assets/alert_image.png` を差し替えて、次を実行する。

```text
python tools/make_bitmap.py assets/alert_image.png 450 251 room_monitor/alert_image.h ALERT_IMG --mode threshold
```

写真やイラストは、`--mode dither` のほうが、向いています。

## 12. 既知の制限

- メール確認の通信で、**サーバーの証明書を確認していません**。クライアントシークレットを送るので、本来は、確認を足すほうが安全です。クライアントシークレットと権限は、**ご自分の責任で**管理してください。
- SCD30 の温度や CO2 は、校正していない場合、実際の値とずれることがあります。
- E-Paper の長期間の運用は、検証中です。
- バッテリーの残量や充電の状態は、プログラムから読めません(公開されている回路図では、ESP32 につながっていないため)。

## 13. フォルダの構成

| フォルダ・ファイル | 内容 |
| :--- | :--- |
| `room_monitor/` | 完成版のスケッチ |
| `buzzer_test/`、`scd30_test/`、`button_test/`、`hw_test/` | 部品ごとの、確認用のスケッチ |
| `tools/` | 文字と画像を、変換するスクリプト |
| `assets/` | アラート画像の元ファイル |

## 関連プロジェクト

- [メールアラート・パトランプ](https://github.com/punitaka/Release_CorporateSlavePatrolLamp) — メール通知をパトランプとブザーで知らせるシリーズの基礎プロジェクト
- [DP192 デジタルホン・メールアラート](https://github.com/punitaka/Release_CorporateSlaveDigitalPhoneDP192) — 1996年製デジタルホンをESP32-C3で再生した関連プロジェクト
- [Regional Engineer — YouTubeチャンネル](https://www.youtube.com/@regional-engineer)

## 14. ライセンスと出典

- このリポジトリのプログラムと資料: MIT License(`LICENSE`)
- 画面の日本語の文字: Noto Sans JP(SIL Open Font License 1.1、`FONT_LICENSE_OFL.txt`)
- Elecrow の公式ドライバーは、含めていません(第5章)
- センサー: Seeed Studio の Grove SCD30(Sensirion の SCD30 を使用)

## 15. リンク集

**本体: ELECROW CrowPanel ESP32-S3 5.79" E-Paper HMI Display**
- [製品ページ](https://www.elecrow.com/crowpanel-esp32-5-79-e-paper-hmi-display-with-272-792-resolution-black-white-color-driven-by-spi-interface.html)
- [Wiki](https://www.elecrow.com/wiki/CrowPanel_ESP32_E-paper_5.79-inch_HMI_Display.html)
- [公式サンプル(GitHub)](https://github.com/Elecrow-RD/CrowPanel-ESP32-5.79-E-paper-HMI-Display-with-272-792)

**センサー: Seeed Grove - CO2 & Temperature & Humidity Sensor (SCD30)**
- [製品ページ](https://www.seeedstudio.com/Grove-CO2-Temperature-Humidity-Sensor-SCD30-p-2911.html)
- [Wiki](https://wiki.seeedstudio.com/Grove-CO2_Temperature_Humidity_Sensor-SCD30/)
