/*
  部屋の状態モニター + メールアラート(Exchange Online)
  CrowPanel 5.79" E-Paper(ESP32-S3)+ Grove SCD30 + パッシブブザー + 2色LED(赤青、共通カソード)

  通常の画面: 左に4行(日付と時刻、CO2、気温、湿度)、右にCO2の棒グラフ(1本=10分の平均)と、状態のアスキーアート
  更新: 全画面更新のみ(約2秒、画面が点滅)。5分ごと(時刻が同期できていれば、毎時 0, 5, 10... 分)

  メールアラート:
  - 5分ごとに、Microsoft Graph API で、前回の確認以降の新着メールを確認する(メールは既読にしない)
  - 新着があると、右側にアラートの画像を出す。画面の更新が終わってから(更新の指示の5秒後以降)、
    ブザーのメロディ(42秒)と、LEDの赤青の交互点滅を始める
  - 確認ボタン(基板の「EXIT」= GPIO1)を押すと、ブザーとLEDが止まり、すぐに通常の画面に戻る
    (押さなくても、画面とLEDは、15分で止まる。ブザーは42秒で止まる)
  - 通常の画面のとき、確認ボタンを押すと、画面をすぐに最新にする
  - ブザーとLEDは、別のタスクで動かす。画面の更新(約2〜6秒の停止)の間も、止まらない
  - ログには、メールの件数だけを出す(件名、差出人、メールアドレスは出さない。ログを貼っても安全なように)

  通信エラーの通知(メールが確認できないことに、気付けるように):
  - Wi-Fiの切断が2分続くか、メール確認が2回続けて失敗すると、右上の状態の表示が「通信エラー」になり、
    赤のLEDだけが、1秒ごとに、ゆっくり点滅する(ブザーは鳴らない)。アラート中は、アラートを優先する
  - 確認ボタンで、点滅だけを止める(画面の表示は、残る)。復帰すると、自動で、通常の表示に戻る

  準備:
  1. secrets.h に、Wi-Fi(2.4GHz)と、Microsoft Entra ID の値を書く(YOUR_... を、ご自分の値に書き換える)。値は、チャットに貼らない
     Entra ID の値が、YOUR_... のままだと、メール確認はせず、画面とセンサーだけが動く
  2. ライブラリ: "Sensirion I2C SCD30"(依存: "Sensirion Core")と、"ArduinoJson"(Benoit Blanchon)
  3. Elecrowのドライバー7ファイルは、公式サンプルから、無変更でコピーする(READMEの第5章)。編集しない。
     Gitには含めない(.gitignore に設定済み)

  配線:
    SCD30  SDA → GPIO14、SCL → GPIO9、VCC → 3V3、GND → GND
    ブザー  IO → GPIO18、VCC → 3V3、GND → GND(9012駆動。LOWで鳴るので、停止中は HIGH にする)
    LED    赤 → 220Ω → GPIO17、青 → 220Ω → GPIO21、共通(中央の足)→ GND
    確認ボタン  基板の「EXIT」(GPIO1)。追加の配線は、いらない

  連続運転の検証用(SOAK_LOG = 1 の間だけ。検証が終わったら、この仕組みごと、削除する):
  - ログを、ESP32のフラッシュに残す(約300KBずつ、最大2ファイル。古いものから、消える)。10分ごとに、状態の行
    (稼働時間、空きメモリ、電波、画面更新の回数、メール確認の成功と失敗、エラーの回数)も、残す
  - 読み方: 同じWi-Fiの中で、ブラウザで http://(装置のIPアドレス)/log を開く(IPアドレスは、起動のログに出る)
            または、USBをつないで、シリアルモニタで l を送信(c = 消す、s = 状態の行を、すぐ出す)
  - ログには、メールの件数と、エラーの番号だけを出す。秘密情報や、メールの内容は、出さない

  テスト(シリアルモニタ。メールが来なくても、アラートの動きを試せる):
    a を送信 → アラートを開始(画面、ブザー、LED)。n を送信 → アラートを解除

  Arduino IDE の「ツール」の設定(すべて):
    ボード                                : ESP32S3 Dev Module
    USB CDC On Boot                       : Disabled
    CPU Frequency                         : 240MHz (WiFi)
    Core Debug Level                      : None
    USB DFU On Boot                       : Disabled
    Erase All Flash Before Sketch Upload  : Disabled
    Events Run On                         : Core 1
    Flash Mode                            : QIO 80MHz
    Flash Size                            : 8MB (64Mb)
    JTAG Adapter                          : Disabled
    Arduino Runs On                       : Core 1
    USB Firmware MSC On Boot              : Disabled
    Partition Scheme                      : Huge APP (3MB No OTA/1MB SPIFFS)
    PSRAM                                 : OPI PSRAM
    Upload Mode                           : UART0 / Hardware CDC
    Upload Speed                          : 115200
    USB Mode                              : Hardware CDC and JTAG
    Zigbee Mode                           : Disabled
    ポート                                : 接続したポート(COM7 など)
  シリアルモニタは 115200bps
*/

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <time.h>
#include <stdarg.h>
#include <esp_system.h>
#include <LittleFS.h>
#include <WebServer.h>
#include <SensirionI2cScd30.h>
#include "EPD.h"
#include "jpfont.h"   // 日本語を含む文字(tools/make_jp_font.py で作る)
#include "alert_image.h"  // アラート画面の画像(tools/make_bitmap.py で作る)
#include "secrets.h"

// SensirionCore の NO_ERROR の定義に合わせる(ライブラリのサンプルと同じ)
#ifdef NO_ERROR
#undef NO_ERROR
#endif
#define NO_ERROR 0

// ArduinoJson の 6系と7系の、どちらでも動くようにする
#if ARDUINOJSON_VERSION_MAJOR >= 7
#define JSON_DOC(name, size) JsonDocument name
#else
#define JSON_DOC(name, size) DynamicJsonDocument name(size)
#endif

// 画面の向き: GPIOの側を下にして立てる向き(EPD.h の Rotation は 180 のままで、使わない)
static const uint16_t SCREEN_ROTATION = 0;

// ---- ピン(READMEの配線表と同じ値) ----
static const int SCD30_SDA_PIN = 14;
static const int SCD30_SCL_PIN = 9;
static const uint32_t SCD30_I2C_CLOCK_HZ = 50000;  // Sensirion推奨は50kHz以下
static const uint16_t SCD30_I2C_TIMEOUT_MS = 200;  // クロックストレッチは最大150ms
static const int BUZZER_PIN = 18;                  // 9012駆動のパッシブブザー。LOWで鳴る
static const int LED_RED_PIN = 17;                 // 2色LED(共通カソード)の赤。HIGHで点灯(基板に実装した向き)
static const int LED_BLUE_PIN = 21;                // 2色LED(共通カソード)の青。HIGHで点灯(基板に実装した向き)
static const int ACK_KEY_PIN = 1;                  // 基板の「EXIT」ボタン。押すと LOW(外付けのプルアップあり)

// ---- 時間 ----
static const unsigned long WIFI_TIMEOUT_MS = 20000;
static const unsigned long NTP_TIMEOUT_MS = 15000;
static const unsigned long WARMUP_MS = 30000;            // 測定の開始から、値が落ち着くまで
static const unsigned long NO_SENSOR_SHOW_MS = 90000;    // センサーが無くても、この時間で最初の表示をする
static const long REFRESH_INTERVAL_S = 300;              // 画面の更新: 5分
static const long BAR_SLOT_S = 600;                      // 棒1本 = 10分の平均
static const time_t EPOCH_VALID_AFTER = 1700000000;      // 時刻が同期済みかの判定
static const int CLEAN_EVERY = 12;                       // この回数ごとに、白で全画面を消してから表示する(残像の対策。12回=1時間)

// ---- 画面のレイアウト(論理座標: 横792 × 縦272) ----
static const int LEFT_X = 16;
static const int ROW_BASE[4] = {60, 124, 188, 252};  // 左の列の4行の、文字の下端の線(ベースライン)
static const int CO2_ROW = 1;                       // CO2の行(0始まり)
static const int LEFT_W = 326;
static const int GRAPH_LEFT = 340;
static const int BAR_W = 20;                        // 棒の幅(実機を見て調整)
static const int BAR_GAP = 8;                       // 棒の間隔(実機を見て調整)
static const int BAR_COUNT = 15;
static const int BASE_Y = 256;
static const int GRAPH_H = 216;
static const int CO2_MIN = 400;
static const int CO2_MAX = 2000;
static const int CO2_FAIR = 800;
static const int CO2_VENT = 1000;
// 状態の表示(グラフの左上。文字28px、1行)。棒の上端は、この下まで
static const int BAR_TOP_LIMIT = 48;
// 日付の形: 1 = 12/05(土) を小さな文字で、時刻を大きな文字で。0 = 05(土) 21:37 を、すべて大きな文字で
static const int DATE_WITH_MONTH = 1;
// アラート: 右側(状態とグラフの場所)に、画像を出す。左の列は、そのまま
static const unsigned long ALERT_SCREEN_MS = 900000;   // アラート画面を出す上限: 15分(確認ボタンで、すぐ解除)
static const unsigned long ALERT_LED_MS = 900000;      // LEDの点滅の上限: 15分(確認ボタンで、すぐ解除)
static const unsigned long BUZZER_DURATION_MS = 42000; // ブザーの鳴動時間: 42秒(ベースと同じ。画面の時間とは別)
static const unsigned long LED_BLINK_MS = 400;         // 赤と青の、切り替えの間隔
static const unsigned long STARTUP_TEST_MS = 3000;     // 起動時に、ブザーとLEDを試す時間(0なら、試さない)
static const unsigned long ALERT_EFFECT_DELAY_MS = 5000; // 画面の更新の指示から、ブザーとLEDを始めるまでの、最短の時間(更新が終わるまでは、始めない)
static const unsigned long CHECK_INTERVAL_MS = 300000; // メール確認の間隔: 5分(ベースと同じ)
static const char *const ALERT_KEYWORD = "";           // 空なら、新着メールは、すべてアラート
// 通信エラーの通知
static const unsigned long NET_ERROR_WIFI_MS = 120000; // Wi-Fiの切断が、この時間続いたら通知(ルーターの再起動くらいでは、出さない)
static const int NET_ERROR_MAIL_FAILS = 2;             // メール確認が、この回数続けて失敗したら通知
static const unsigned long NET_LED_BLINK_MS = 1000;    // 赤のLEDの、点灯と消灯の時間
static const unsigned long MAIL_RECHECK_MS = 15000;    // Wi-Fiが復帰してから、メールを確認し直すまで
static const char *const NET_ERROR_TEXT = "通信エラー(メール確認できません)";
static const int MAIL_TOP = 10;                        // 1回の確認で取得するメールの上限(下のURLの $top と同じ)

// ---- 連続運転の検証用: ログを、ESP32のフラッシュに残す(検証が終わったら、この仕組みごと、削除する) ----
static const int SOAK_LOG = 1;                         // 1 = ログを、フラッシュに残して、Wi-Fi経由でも読めるようにする。0 = 何もしない
static const size_t SOAK_LOG_MAX_BYTES = 300000;       // ログファイル1つの上限。超えたら、古いほうに切り替える(最大2ファイル)
static const unsigned long SOAK_STATUS_MS = 600000;    // 状態の行(メモリ、電波、回数)を残す間隔: 10分
static const char *const SOAK_LOG_PATH = "/soak.log";
static const char *const SOAK_LOG_OLD_PATH = "/soak_old.log";
static const int ALERT_IMG_X = 340;
static const int ALERT_IMG_Y = 10;
static const char *const WEEKDAY[7] = {"日", "月", "火", "水", "木", "金", "土"};

static const size_t IMAGE_BYTES = 27200;
uint8_t ImageBW[IMAGE_BYTES];

SensirionI2cScd30 sensor;
static char errorMessage[64];
static bool sensor_ready = false;
static unsigned long last_init_try = 0;
static unsigned long sensor_start_ms = 0;
static unsigned long last_poll_ms = 0;
static int fail_count = 0;
static bool first_reading_skipped = false;

static bool have_reading = false;
static float last_co2 = 0.0f;
static float last_temp = 0.0f;
static float last_hum = 0.0f;

static float acc_sum = 0.0f;       // いまの10分の、CO2の合計
static int acc_count = 0;
static int hist_done[BAR_COUNT - 1];  // 終わった10分の平均(0は、データなし)。左が古い
static long current_slot = -1;
static bool prev_synced = false;

static bool time_synced = false;
static bool refreshed_once = false;
static bool prev_inverted = false;  // 前回の画面で、CO2の行が黒ベタ(反転)だったか
static bool alert_active = false;   // アラート画面を出している間は true
static bool prev_alert = false;     // 前回の画面が、アラート画面だったか
static bool force_refresh = false;  // すぐに画面を更新する
static unsigned long alert_start_ms = 0;
static int refresh_count = 0;
static time_t next_refresh_epoch = 0;
static unsigned long last_refresh_ms = 0;
static unsigned long boot_ms = 0;
static unsigned long last_wifi_try = 0;

static bool mail_enabled = false;              // Entra ID の値が書かれていれば true
static String access_token = "";
static unsigned long token_expiry_ms = 0;
static time_t last_email_check_epoch = 0;      // 前回のメール確認の時刻(Unix時間)
static unsigned long last_mail_check_ms = 0;
static String prev_mail_ids[MAIL_TOP];         // 前回の確認で取得したメールのID(同じメールを、2回数えないため。ログには出さない)
static int prev_mail_id_count = 0;

// 通信エラーの通知
static bool net_error = false;                 // 通信エラーを表示している
static bool prev_net_error = false;            // 前回の画面が、通信エラーの表示だったか
static bool net_led_muted = false;             // 確認ボタンで、点滅を止めた
static int mail_fail_streak = 0;               // メール確認の、続けての失敗の回数
static bool wifi_is_down = false;
static unsigned long wifi_down_since_ms = 0;
static volatile bool net_led_blink = false;    // 赤のLEDを、ゆっくり点滅させる(別のタスクが読む)
static bool ntp_started = false;               // 時刻合わせを、始めた
static bool ntp_waiting = false;               // あとから始めた時刻合わせの、完了を待っている

// 連続運転の検証用
static bool soak_ready = false;              // フラッシュのファイルシステムが、使える
static bool web_started = false;
static unsigned long last_soak_status_ms = 0;
static int sensor_err_count = 0;             // センサーの読み取りエラーの回数
static int mail_ok_count = 0;                // メール確認の成功の回数
static int mail_fail_count = 0;              // メール確認の失敗の回数
static int token_ok_count = 0;               // アクセストークンを取得した回数
static int wifi_reconnect_count = 0;         // Wi-Fiの再接続を試した回数
static WebServer web(80);
static volatile bool ack_event = false;        // 確認ボタンが押された(別のタスクが検出して、loop()が処理する)
static volatile bool effects_pending = false;  // ブザーとLEDの開始を、待っている
static volatile bool alert_screen_ready = false; // アラート画面の更新が、終わった
static volatile unsigned long effects_at_ms = 0; // ブザーとLEDを、始めてよい時刻(これ以降で、画面の更新が終わっていれば、始める)

// ---- ログ(Serialに出すと同時に、検証用に、フラッシュのファイルへ残す)----
static String soak_stamp() {
  time_t t = time(nullptr);
  char b[48];
  if (t > EPOCH_VALID_AFTER) {
    struct tm lt;
    localtime_r(&t, &lt);
    snprintf(b, sizeof(b), "[%04d-%02d-%02d %02d:%02d:%02d] ", lt.tm_year + 1900, lt.tm_mon + 1, lt.tm_mday, lt.tm_hour, lt.tm_min, lt.tm_sec);
  } else {
    snprintf(b, sizeof(b), "[起動後 %lu 秒] ", millis() / 1000UL);
  }
  return String(b);
}

static void soak_append(const char *text) {
  if (!SOAK_LOG || !soak_ready) {
    return;
  }
  // 毎回の、決まりきった行は、ファイルに残さない(Serialには、出る)。7日間ぶんが、収まるようにするため
  //   - 「画面を更新 ... 消去なし」(回数は、状態の行に、残る。「消去あり」は、アラートや、1時間ごとの更新なので、残す)
  //   - 「--- メール確認 ---」、「新着メール: 0 件 ...」(成功と失敗の回数は、状態の行に、残る)
  if ((strncmp(text, "画面を更新", strlen("画面を更新")) == 0 && strstr(text, "消去なし") != nullptr) ||
      strncmp(text, "--- メール確認 ---", strlen("--- メール確認 ---")) == 0 ||
      strncmp(text, "新着メール: 0 件", strlen("新着メール: 0 件")) == 0) {
    return;
  }
  File f = LittleFS.open(SOAK_LOG_PATH, FILE_APPEND);
  if (!f) {
    return;
  }
  if (f.size() >= SOAK_LOG_MAX_BYTES) {  // 上限を超えたら、古いログに切り替える(その前の古いログは、消える)
    f.close();
    LittleFS.remove(SOAK_LOG_OLD_PATH);
    LittleFS.rename(SOAK_LOG_PATH, SOAK_LOG_OLD_PATH);
    f = LittleFS.open(SOAK_LOG_PATH, FILE_WRITE);
    if (!f) {
      return;
    }
  }
  f.print(soak_stamp());
  f.print(text);
  f.close();  // 毎回、閉じる(電源が切れても、ログが残るように)
}

void dlogf(const char *fmt, ...) {
  char buf[512];
  va_list ap;
  va_start(ap, fmt);
  vsnprintf(buf, sizeof(buf), fmt, ap);
  va_end(ap);
  Serial.print(buf);
  soak_append(buf);
}

void dlogln(const String &text) {
  Serial.println(text);
  String line = text + "\n";
  soak_append(line.c_str());
}

static const char *reset_reason_text() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON: return "電源の投入";
    case ESP_RST_EXT: return "外部のリセット";
    case ESP_RST_SW: return "ソフトウェアのリセット";
    case ESP_RST_PANIC: return "プログラムの異常(パニック)";
    case ESP_RST_INT_WDT: return "割り込みのウォッチドッグ";
    case ESP_RST_TASK_WDT: return "タスクのウォッチドッグ";
    case ESP_RST_WDT: return "ウォッチドッグ";
    case ESP_RST_DEEPSLEEP: return "スリープからの復帰";
    case ESP_RST_BROWNOUT: return "電圧の低下(ブラウンアウト)";
    default: return "その他";
  }
}

// 状態の行: 連続運転で、メモリの減りや、電波、エラーの回数を、見るため
static void soak_status() {
  dlogf("状態: 稼働 %lu 分  空きメモリ %u(最小 %u)バイト  電波 %d dBm  画面更新 %d 回  メール確認 成功 %d / 失敗 %d  トークン取得 %d 回  センサーのエラー %d 回  Wi-Fi再接続 %d 回\n",
        millis() / 60000UL, (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(), WiFi.status() == WL_CONNECTED ? WiFi.RSSI() : 0,
        refresh_count, mail_ok_count, mail_fail_count, token_ok_count, sensor_err_count, wifi_reconnect_count);
}

static void soak_dump_file(const char *path) {
  File f = LittleFS.open(path, FILE_READ);
  if (!f) {
    return;
  }
  Serial.printf("----- %s -----\n", path);
  while (f.available()) {
    Serial.write(f.read());
  }
  f.close();
}

// シリアルモニタで l を送信: 保存したログを、すべて表示する(古いほうが先)
static void soak_dump() {
  if (!soak_ready) {
    Serial.println("ログのファイルは、使えません");
    return;
  }
  soak_dump_file(SOAK_LOG_OLD_PATH);
  soak_dump_file(SOAK_LOG_PATH);
  Serial.println("----- 以上 -----");
}

// シリアルモニタで c を送信: 保存したログを、消す
static void soak_clear() {
  if (!soak_ready) {
    return;
  }
  LittleFS.remove(SOAK_LOG_PATH);
  LittleFS.remove(SOAK_LOG_OLD_PATH);
  Serial.println("保存したログを、消しました");
}

// Wi-Fi経由で、ログを読む(検証の間だけ。家の中のネットワークの中でだけ、読める。ログには、秘密情報を出していない)
static void web_send_file(const char *path) {
  File f = LittleFS.open(path, FILE_READ);
  if (!f) {
    web.send(404, "text/plain; charset=utf-8", "ログがありません");
    return;
  }
  web.streamFile(f, "text/plain; charset=utf-8");
  f.close();
}

static void setup_web() {
  if (!SOAK_LOG || !soak_ready || WiFi.status() != WL_CONNECTED) {
    return;
  }
  web.on("/", []() {
    String body = "部屋の状態モニター(検証用)\n/log      : いまのログ\n/log_old  : 古いログ\n";
    body += "稼働 " + String(millis() / 60000UL) + " 分、空きメモリ " + String(ESP.getFreeHeap()) + " バイト\n";
    web.send(200, "text/plain; charset=utf-8", body);
  });
  web.on("/log", []() { web_send_file(SOAK_LOG_PATH); });
  web.on("/log_old", []() { web_send_file(SOAK_LOG_OLD_PATH); });
  web.begin();
  web_started = true;
  dlogf("検証用: ブラウザで http://%s/log を開くと、ログを読めます\n", WiFi.localIP().toString().c_str());
}

bool report_error(const char* where, int16_t err) {
  if (err == NO_ERROR) {
    return false;
  }
  errorToString(err, errorMessage, sizeof errorMessage);
  sensor_err_count++;
  dlogf("エラー %s: %s\n", where, errorMessage);
  return true;
}

bool init_sensor() {
  last_init_try = millis();
  sensor.begin(Wire, SCD30_I2C_ADDR_61);
  sensor.stopPeriodicMeasurement();  // 前回の測定が続いていても確実に止める(失敗は無視)
  if (report_error("startPeriodicMeasurement", sensor.startPeriodicMeasurement(0))) {
    return false;
  }
  sensor_start_ms = millis();
  first_reading_skipped = false;
  fail_count = 0;
  dlogln("SCD30の測定を開始");
  return true;
}

bool epoch_now(time_t &t) {
  t = time(nullptr);
  return t > EPOCH_VALID_AFTER;
}

long slot_now() {
  time_t t;
  if (time_synced && epoch_now(t)) {
    return (long)(t / BAR_SLOT_S);
  }
  return (long)(millis() / 1000UL / BAR_SLOT_S);
}

// 10分の区切りを越えたら、終わった10分の平均を、棒のデータに足す
void update_slot() {
  if (time_synced != prev_synced) {  // 時刻の基準が変わったら、区切りをやり直す
    prev_synced = time_synced;
    current_slot = -1;
  }
  long s = slot_now();
  if (current_slot < 0 || s - current_slot > BAR_COUNT) {
    current_slot = s;
    acc_sum = 0.0f;
    acc_count = 0;
    return;
  }
  while (current_slot < s) {
    int v = acc_count > 0 ? (int)(acc_sum / acc_count + 0.5f) : 0;
    for (int i = 0; i < BAR_COUNT - 2; i++) {
      hist_done[i] = hist_done[i + 1];
    }
    hist_done[BAR_COUNT - 2] = v;
    acc_sum = 0.0f;
    acc_count = 0;
    current_slot++;
  }
}

void poll_sensor() {
  if (!sensor_ready) {
    if (millis() - last_init_try >= 5000) {
      sensor_ready = init_sensor();
    }
    return;
  }
  if (millis() - last_poll_ms < 500) {
    return;
  }
  last_poll_ms = millis();

  uint16_t ready = 0;
  if (report_error("getDataReady", sensor.getDataReady(ready))) {
    if (++fail_count >= 20) {  // 通信が続けて失敗したら、初期化からやり直す
      sensor_ready = false;
    }
    return;
  }
  fail_count = 0;
  if (!ready) {
    return;
  }

  float co2 = 0.0f;
  float temperature = 0.0f;
  float humidity = 0.0f;
  if (report_error("readMeasurementData", sensor.readMeasurementData(co2, temperature, humidity))) {
    return;
  }
  if (!first_reading_skipped) {  // 起動直後の1回目は、信頼できないので捨てる
    first_reading_skipped = true;
    return;
  }
  if (co2 <= 0.0f) {
    return;
  }
  last_co2 = co2;
  last_temp = temperature;
  last_hum = humidity;
  have_reading = true;
  if (millis() - sensor_start_ms >= WARMUP_MS) {  // 落ち着いた値だけを、平均に使う
    acc_sum += co2;
    acc_count++;
  }
}

int bar_height(int co2) {
  long h = (long)(co2 - CO2_MIN) * GRAPH_H / (CO2_MAX - CO2_MIN);
  if (h < 4) h = 4;
  if (h > GRAPH_H) h = GRAPH_H;
  return (int)h;
}

void draw_graph(const int *bars) {
  // 1000ppm の目安線(点線)
  int y_vent = BASE_Y - bar_height(CO2_VENT);
  for (int x = GRAPH_LEFT; x < GRAPH_LEFT + BAR_COUNT * (BAR_W + BAR_GAP); x += 8) {
    EPD_DrawLine(x, y_vent, x + 3, y_vent, BLACK);
  }
  for (int i = 0; i < BAR_COUNT; i++) {
    int co2 = bars[i];
    if (co2 <= 0) continue;
    int h = bar_height(co2);
    if (BASE_Y - h < BAR_TOP_LIMIT) h = BASE_Y - BAR_TOP_LIMIT;  // 高すぎる棒は、状態の表示に、かからない高さで止める
    int x0 = GRAPH_LEFT + i * (BAR_W + BAR_GAP);
    EPD_DrawRectangle(x0, BASE_Y - h, x0 + BAR_W, BASE_Y, BLACK, 1);
    if (co2 >= CO2_FAIR && co2 < CO2_VENT) {
      // 注意: 棒に白い横線を入れて、網掛けにする
      for (int y = BASE_Y - h + 2; y < BASE_Y; y += 4) {
        EPD_DrawLine(x0, y, x0 + BAR_W - 1, y, WHITE);
      }
    }
  }
  EPD_DrawLine(GRAPH_LEFT - 8, BASE_Y + 1, GRAPH_LEFT + BAR_COUNT * (BAR_W + BAR_GAP), BASE_Y + 1, BLACK);
}

// ---- 日本語を含む文字(jpfont.h)を描く ----
// UTF-8の文字列から、1文字分のUnicodeの番号を取り出して、次の位置を返す
static const uint8_t* utf8_next(const uint8_t *p, uint16_t &code) {
  if (p[0] < 0x80) {
    code = p[0];
    return p + 1;
  }
  if ((p[0] & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
    code = ((p[0] & 0x1F) << 6) | (p[1] & 0x3F);
    return p + 2;
  }
  if ((p[0] & 0xF0) == 0xE0 && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
    code = ((p[0] & 0x0F) << 12) | ((p[1] & 0x3F) << 6) | (p[2] & 0x3F);
    return p + 3;
  }
  code = '?';
  return p + 1;
}

static const JpGlyph* jp_find(const JpFont &f, uint16_t code) {
  int lo = 0;
  int hi = f.count - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (f.glyphs[mid].code == code) return &f.glyphs[mid];
    if (f.glyphs[mid].code < code) {
      lo = mid + 1;
    } else {
      hi = mid - 1;
    }
  }
  return nullptr;
}

// 文字列を描く。baseline は、文字の下端の線のy座標。描いたあとの、右端のxを返す
int jp_draw_text(const JpFont &f, int x, int baseline, const char *utf8, uint16_t color) {
  const uint8_t *p = (const uint8_t *)utf8;
  int top = baseline - f.ascent;
  while (*p) {
    uint16_t code;
    p = utf8_next(p, code);
    const JpGlyph *g = jp_find(f, code);
    if (!g) g = jp_find(f, '?');  // フォントに無い文字は「?」にする(文言を足したら、フォントを作り直す)
    if (!g) continue;
    int row_bytes = (g->w + 7) / 8;
    const uint8_t *bmp = f.bitmap + g->offset;
    for (int row = 0; row < f.height; row++) {
      for (int col = 0; col < g->w; col++) {
        if (bmp[row * row_bytes + col / 8] & (0x80 >> (col % 8))) {
          int px = x - f.margin + col;
          int py = top + row;
          if (px >= 0 && px < 792 && py >= 0 && py < 272) {
            Paint_SetPixel(px, py, color);
          }
        }
      }
    }
    x += g->adv;
  }
  return x;
}

// アラート画面の画像を描く(1が黒の、白黒のビットマップ)
void draw_alert_image() {
  const int row_bytes = (ALERT_IMG_W + 7) / 8;
  for (int y = 0; y < ALERT_IMG_H; y++) {
    for (int x = 0; x < ALERT_IMG_W; x++) {
      if (ALERT_IMG[y * row_bytes + x / 8] & (0x80 >> (x % 8))) {
        Paint_SetPixel(ALERT_IMG_X + x, ALERT_IMG_Y + y, BLACK);
      }
    }
  }
}

void draw_frame() {
  Paint_Clear(WHITE);

  // 左の列の文字(Noto Sans JP から作った jpfont.h)。数字の部分と、小さな単位を、分けて描く
  char label[4][28];
  char date_text[24] = "";
  const char *unit[4] = {nullptr, nullptr, nullptr, nullptr};
  time_t t;
  if (time_synced && epoch_now(t)) {
    struct tm lt;
    localtime_r(&t, &lt);
    const char *wd = WEEKDAY[lt.tm_wday % 7];
    if (DATE_WITH_MONTH) {
      snprintf(date_text, sizeof(date_text), "%02d/%02d(%s)", lt.tm_mon + 1, lt.tm_mday, wd);
      snprintf(label[0], sizeof(label[0]), "%02d:%02d", lt.tm_hour, lt.tm_min);
    } else {
      snprintf(label[0], sizeof(label[0]), "%02d(%s) %02d:%02d", lt.tm_mday, wd, lt.tm_hour, lt.tm_min);
    }
  } else if (DATE_WITH_MONTH) {
    snprintf(date_text, sizeof(date_text), "--/--(-)");
    snprintf(label[0], sizeof(label[0]), "--:--");
  } else {
    snprintf(label[0], sizeof(label[0]), "--(-) --:--");
  }
  if (have_reading) {
    snprintf(label[1], sizeof(label[1]), "CO2 %d", (int)(last_co2 + 0.5f));
    snprintf(label[2], sizeof(label[2]), "気温 %.1f℃", last_temp);
    snprintf(label[3], sizeof(label[3]), "湿度 %.1f％", last_hum);
  } else {
    snprintf(label[1], sizeof(label[1]), "CO2 ----");
    snprintf(label[2], sizeof(label[2]), "気温 --.-℃");
    snprintf(label[3], sizeof(label[3]), "湿度 --.-％");
  }
  unit[1] = "ppm";

  int co2_now = have_reading ? (int)(last_co2 + 0.5f) : 0;
  for (int i = 0; i < 4; i++) {
    int base = ROW_BASE[i];
    uint16_t ink = BLACK;
    if (i == CO2_ROW && co2_now >= CO2_VENT) {
      // 換気が必要: 黒ベタに白抜き文字
      EPD_DrawRectangle(0, base - 48, LEFT_W, base + 14, BLACK, 1);
      ink = WHITE;
    }
    int x_start = LEFT_X;
    if (i == 0 && DATE_WITH_MONTH) {
      x_start = jp_draw_text(JP_FONT_S, LEFT_X, base, date_text, ink) + 12;  // 日付は小さな文字
    }
    int x_end = jp_draw_text(JP_FONT_L, x_start, base, label[i], ink);
    if (unit[i]) {
      jp_draw_text(JP_FONT_S, x_end + 8, base, unit[i], ink);
    }
  }

  if (alert_active) {
    draw_alert_image();  // 右側(状態とグラフの場所)に、画像を出す
    return;
  }

  // 状態の表示(グラフの左上)。状態と条件、アスキーアート(1行、28px)
  const char *status = "データなし";
  if (have_reading) {
    if (co2_now < CO2_FAIR) {
      status = "快適(800未満)  （・∀・）ｲｲ!!";
    } else if (co2_now < CO2_VENT) {
      status = "注意(800-1000) |д｀)д｀)ﾁﾗﾘｽﾞﾑ";
    } else {
      status = "換気(1000以上) (´・ω・｀)ｶﾝｷｼﾛ";
    }
  }
  if (net_error) {
    status = NET_ERROR_TEXT;  // 通信エラーのときは、状態の代わりに出す(左の測定値と、グラフは、そのまま)
  }
  uint16_t status_ink = BLACK;
  if (net_error) {
    // 目立つように、黒ベタに白抜き文字(CO2の行と同じ見せ方)
    EPD_DrawRectangle(GRAPH_LEFT - 8, 0, EPD_W - 11, BAR_TOP_LIMIT - 4, BLACK, 1);
    status_ink = WHITE;
  }
  jp_draw_text(JP_FONT_S, GRAPH_LEFT, 34, status, status_ink);

  // 棒グラフ: 終わった10分の平均 + いまの10分の平均(一番右)
  int bars[BAR_COUNT];
  for (int i = 0; i < BAR_COUNT - 1; i++) {
    bars[i] = hist_done[i];
  }
  bars[BAR_COUNT - 1] = acc_count > 0 ? (int)(acc_sum / acc_count + 0.5f) : (have_reading ? co2_now : 0);
  draw_graph(bars);
}

// 全画面更新のみ(公式サンプル Global_refresh と同じ順番)
void refresh_screen() {
  unsigned long t0 = millis();

  // 黒ベタの行が出入りするとき、と、一定回数ごとに、先に白で全画面を消して、前の画像の跡を減らす(約4秒)
  bool inverted = have_reading && (int)(last_co2 + 0.5f) >= CO2_VENT;
  bool need_clean = refreshed_once && (inverted != prev_inverted || alert_active != prev_alert || net_error != prev_net_error ||
                     refresh_count % CLEAN_EVERY == 0);
  if (need_clean) {
    EPD_FastMode1Init();
    EPD_Display_Clear();
    EPD_Update();
  }

  draw_frame();
  unsigned long t1 = millis();
  EPD_FastMode1Init();
  EPD_Display(ImageBW);
  EPD_FastUpdate();
  EPD_DeepSleep();
  unsigned long t2 = millis();

  time_t t;
  if (time_synced && epoch_now(t)) {
    next_refresh_epoch = (t / REFRESH_INTERVAL_S + 1) * REFRESH_INTERVAL_S;
  }
  last_refresh_ms = millis();
  refreshed_once = true;
  prev_inverted = inverted;
  prev_alert = alert_active;
  prev_net_error = net_error;
  if (alert_active) alert_screen_ready = true;  // アラート画面の更新が終わった(ブザーとLEDを始めてよい)
  force_refresh = false;
  refresh_count++;
  dlogf("画面を更新  CO2=%d ppm  %s  描画(消去を含む) %lu ms  更新 %lu ms\n", have_reading ? (int)(last_co2 + 0.5f) : -1, need_clean ? "消去あり" : "消去なし", t1 - t0, t2 - t1);
}

bool refresh_due() {
  if (force_refresh) return true;
  if (alert_active) return false;  // アラート画面の間は、決まった時刻の更新は、しない
  unsigned long up = millis() - boot_ms;
  if (!refreshed_once) {
    // 最初の表示: センサーが落ち着いてから。センサーが無い場合は、一定時間で、データなしの表示にする
    return (up >= WARMUP_MS && have_reading) || up >= NO_SENSOR_SHOW_MS;
  }
  time_t t;
  if (time_synced && epoch_now(t)) {
    return t >= next_refresh_epoch;
  }
  return millis() - last_refresh_ms >= (unsigned long)REFRESH_INTERVAL_S * 1000UL;
}

// ---- ブザーとLED(別のタスクで動かす。画面の更新で止まらない)----
// メインの loop() からは、命令(buzzer_cmd, led_cmd)を書くだけ。1 = 開始、2 = 停止
static volatile int buzzer_cmd = 0;
static volatile int led_cmd = 0;

// メロディ(ベースのスケッチと同じ)
static const int ALERT_MELODY[] = {
  698, 740, 831, 831, 831, 831, 831, 554, 554, 554, 831, 740,
  698, 740, 622, 1047, 1047, 932, 1047, 1109, 932, 1047, 1109, 1047,
  932, 932, 1047, 1047, 1245, 1109, 698, 740, 740, 831, 932, 880,
  880, 740, 698, 622, 698, 831, 1109, 932, 1109, 1047, 1047, 1109
};
// 各音符の長さ(1.0 = 4分音符、0.5 = 8分音符)
static const float ALERT_DURATION[] = {
  0.5, 0.5, 1.0, 0.5, 1.0, 1.0, 1.0, 0.5, 1.5, 0.5, 0.5, 0.5,
  1.0, 0.5, 1.0, 1.0, 1.0, 0.5, 0.5, 1.5, 0.5, 0.5, 1.0, 0.5,
  1.0, 1.0, 1.0, 0.5, 1.0, 1.5, 0.5, 0.5, 0.5, 1.0, 1.0, 1.0,
  0.5, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 1.0, 2.0, 1.0, 0.5, 5.0
};
static const int ALERT_MELODY_LEN = sizeof(ALERT_MELODY) / sizeof(ALERT_MELODY[0]);
static_assert(sizeof(ALERT_MELODY) / sizeof(ALERT_MELODY[0]) == sizeof(ALERT_DURATION) / sizeof(ALERT_DURATION[0]),
              "ALERT_MELODY と ALERT_DURATION の要素数が一致していません");
static const float BPM = 190.0f;
static const float NOTE_GAP_RATIO = 0.08f;        // 各音符の間に入れる無音の比率
static const unsigned long REPEAT_WAIT_MS = 3000; // 1フレーズのあとの待ち時間

// ブザーのピンは、起動時に1回だけ LEDC(PWM)につなぎ、そのあとは切り離さない。
// tone() と noTone() は使わない(noTone() の後始末は別のタスクで後から実行されるため、直後に pinMode() すると、
// 同じメモリを2回解放して、異常終了することがあった)
static const uint8_t BUZZER_BITS = 10;
static const uint32_t BUZZER_DUTY_OFF = (1 << BUZZER_BITS) - 1;  // 最大値 = 常に HIGH

void buzzer_idle() {
  ledcWrite(BUZZER_PIN, BUZZER_DUTY_OFF);  // 停止中は HIGH(9012のモジュールは、LOWで鳴るため。試験で確認済み)
}

// 起動時に1回だけ呼ぶ
void buzzer_init() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, HIGH);
  ledcAttach(BUZZER_PIN, 1000, BUZZER_BITS);
  buzzer_idle();
}

void led_off() {
  digitalWrite(LED_RED_PIN, LOW);
  digitalWrite(LED_BLUE_PIN, LOW);
}

void alert_task(void *arg) {
  bool buzzer_on = false;
  unsigned long buzzer_t0 = 0;
  int note = 0;
  bool in_gap = false;
  bool waiting = false;
  unsigned long phase_t0 = 0;
  unsigned long sound_ms = 0;
  unsigned long gap_ms = 0;
  bool led_on = false;
  unsigned long led_t0 = 0;
  unsigned long led_last = 0;
  bool led_phase = false;
  bool net_led_used = false;   // 通信エラーの点滅で、LEDを使っている
  bool key_state = false;      // 確認ボタンが、押されているか
  unsigned long key_t0 = 0;

  auto start_note = [&](unsigned long t) {
    int total = (int)(60000.0f / BPM * ALERT_DURATION[note] + 0.5f);
    sound_ms = (unsigned long)(total * (1.0f - NOTE_GAP_RATIO));
    gap_ms = total - sound_ms;
    phase_t0 = t;
    in_gap = false;
    waiting = false;
    if (ALERT_MELODY[note] > 0) {
      ledcWriteTone(BUZZER_PIN, ALERT_MELODY[note]);
    } else {
      buzzer_idle();
    }
  };

  for (;;) {
    unsigned long now = millis();

    // アラートの開始から、一定の時間がたち、アラート画面の更新が終わったら、ブザーとLEDを始める
    // (画面の更新が、失敗などで、終わらなくても、15秒後には、始める)
    if (effects_pending) {
      bool due = (long)(now - effects_at_ms) >= 0;
      bool timeout = (long)(now - (effects_at_ms + 15000UL)) >= 0;
      if ((due && alert_screen_ready) || timeout) {
        effects_pending = false;
        buzzer_cmd = 1;
        led_cmd = 1;
      }
    }

    int bc = buzzer_cmd;
    if (bc) {
      buzzer_cmd = 0;
      if (bc == 1) {
        buzzer_on = true;
        buzzer_t0 = now;
        note = 0;
        in_gap = false;
        waiting = false;
        phase_t0 = 0;
      } else {
        buzzer_on = false;
        buzzer_idle();
      }
    }
    int lc = led_cmd;
    if (lc) {
      led_cmd = 0;
      if (lc == 1) {
        led_on = true;
        led_t0 = now;
        led_last = 0;
        led_phase = false;
      } else {
        led_on = false;
        led_off();
      }
    }

    if (buzzer_on) {
      if (now - buzzer_t0 >= BUZZER_DURATION_MS) {
        buzzer_on = false;
        buzzer_idle();
      } else if (waiting) {
        if (now - phase_t0 >= REPEAT_WAIT_MS) {
          note = 0;
          start_note(now);
        }
      } else if (phase_t0 == 0) {
        start_note(now);
      } else if (!in_gap) {
        if (now - phase_t0 >= sound_ms) {
          buzzer_idle();
          in_gap = true;
          phase_t0 = now;
        }
      } else if (now - phase_t0 >= gap_ms) {
        note++;
        if (note >= ALERT_MELODY_LEN) {
          buzzer_idle();
          waiting = true;
          phase_t0 = now;
        } else {
          start_note(now);
        }
      }
    }

    if (led_on) {
      if (now - led_t0 >= ALERT_LED_MS) {
        led_on = false;
        led_off();
      } else if (now - led_last >= LED_BLINK_MS) {
        led_last = now;
        led_phase = !led_phase;
        digitalWrite(LED_RED_PIN, led_phase ? HIGH : LOW);
        digitalWrite(LED_BLUE_PIN, led_phase ? LOW : HIGH);
      }
    }

    // 通信エラー: 赤だけを、ゆっくり点滅(アラートのLEDが動いている間は、しない)
    if (net_led_blink && !led_on) {
      net_led_used = true;
      digitalWrite(LED_RED_PIN, (now / NET_LED_BLINK_MS) % 2 == 0 ? HIGH : LOW);
      digitalWrite(LED_BLUE_PIN, LOW);
    } else if (net_led_used) {
      net_led_used = false;
      if (!led_on) led_off();
    }

    // 確認ボタン(押すと LOW)。40ms以内の、ちらつきは、無視する
    bool pressed = digitalRead(ACK_KEY_PIN) == LOW;
    if (pressed != key_state && now - key_t0 >= 40) {
      key_t0 = now;
      key_state = pressed;
      if (pressed) {
        ack_event = true;
      }
    }

    vTaskDelay(pdMS_TO_TICKS(5));
  }
}

// ---- アラートの開始と解除 ----
void start_alert(const char *why) {
  if (alert_active) {
    dlogln("アラート中です。新しいアラートでは、時間を延ばしません");
    return;
  }
  alert_active = true;
  alert_start_ms = millis();
  force_refresh = true;  // 画面は、メインのloop()で更新する(約2〜6秒)
  // ブザーとLEDは、画面の更新の指示から、ALERT_EFFECT_DELAY_MS(5秒)たち、かつ、画面の更新が終わってから、別のタスクが始める
  alert_screen_ready = false;
  effects_at_ms = millis() + ALERT_EFFECT_DELAY_MS;
  effects_pending = true;
  dlogf("アラートを開始しました(%s)。ブザーとLEDは、画面の更新が終わってから、始めます\n", why);
}

void stop_alert(const char *why) {
  alert_active = false;
  effects_pending = false;  // まだ始めていなければ、始めない
  buzzer_cmd = 2;
  led_cmd = 2;
  force_refresh = true;
  dlogf("アラートを解除しました(%s)\n", why);
}

// シリアルモニタからの、アラートのテスト
void handle_serial() {
  while (Serial.available()) {
    int c = Serial.read();
    if (c == 'a' || c == 'A') {
      start_alert("テスト");
    } else if (c == 'n' || c == 'N') {
      stop_alert("テスト");
    } else if (c == 'l' || c == 'L') {
      soak_dump();
    } else if (c == 'c' || c == 'C') {
      soak_clear();
    } else if (c == 's' || c == 'S') {
      soak_status();
    }
  }
}

// 確認ボタン(基板の「EXIT」)。アラート中は解除、通信エラーの点滅中は点滅を止める、それ以外は画面を最新にする
void handle_key() {
  if (!ack_event) {
    return;
  }
  ack_event = false;
  if (alert_active) {
    stop_alert("確認ボタン");
  } else if (net_error && !net_led_muted) {
    net_led_muted = true;
    net_led_blink = false;
    dlogln("確認ボタン: 通信エラーの点滅を止めました");
  } else {
    force_refresh = true;
    dlogln("確認ボタン: 画面をすぐに最新にします");
  }
}

// ---- メール確認(Microsoft Graph API。ベースのスケッチと同じ手順)----
static bool entra_configured() {
  return strcmp(ENTRA_TENANT_ID, "YOUR_TENANT_ID") != 0 && strcmp(ENTRA_CLIENT_ID, "YOUR_CLIENT_ID") != 0 &&
         strcmp(ENTRA_CLIENT_SECRET, "YOUR_CLIENT_SECRET") != 0 && strcmp(MAILBOX_ADDRESS, "YOUR_MAILBOX_ADDRESS") != 0;
}

// アクセストークンの取得(有効な間は、使い回す)
bool get_access_token() {
  if (access_token.length() > 0 && (long)(token_expiry_ms - millis()) > 0) {
    return true;
  }
  // 注意: サーバー証明書の確認をしていない(ベースのスケッチと同じ動き)。クライアントシークレットを送るので、
  //       あとで、ルートCAの確認(setCACert)を、足すことを勧める
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  String url = String("https://login.microsoftonline.com/") + ENTRA_TENANT_ID + "/oauth2/v2.0/token";
  String payload = String("client_id=") + ENTRA_CLIENT_ID + "&scope=https://graph.microsoft.com/.default" +
                   "&client_secret=" + ENTRA_CLIENT_SECRET + "&grant_type=client_credentials";
  dlogln("アクセストークンを取得しています...");
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  if (!http.begin(client, url)) {
    dlogln("トークン取得: 接続を始められません");
    return false;
  }
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  int code = http.POST(payload);
  if (code != 200) {
    dlogf("トークン取得エラー: HTTP %d\n", code);
    http.end();
    return false;
  }
  String response = http.getString();
  http.end();
  JSON_DOC(doc, 2048);
  if (deserializeJson(doc, response)) {
    dlogln("トークン取得: JSON解析エラー");
    return false;
  }
  access_token = doc["access_token"].as<String>();
  long expires_in = doc["expires_in"].as<long>();
  token_expiry_ms = millis() + (unsigned long)expires_in * 1000UL - 60000UL;
  dlogln("アクセストークンを取得しました");
  token_ok_count++;
  return access_token.length() > 0;
}

// Graph APIの呼び出し。失敗したら、空の文字列を返す。URLや、メールアドレスは、ログに出さない
String graph_get(const String &endpoint) {
  if (!get_access_token()) {
    return "";
  }
  WiFiClientSecure client;
  client.setInsecure();
  HTTPClient http;
  http.setConnectTimeout(10000);
  http.setTimeout(15000);
  if (!http.begin(client, String("https://graph.microsoft.com/v1.0") + endpoint)) {
    dlogln("Graph API: 接続を始められません");
    return "";
  }
  http.addHeader("Authorization", "Bearer " + access_token);
  int code = http.GET();
  String response = http.getString();
  http.end();
  if (code != 200) {
    dlogf("Graph APIエラー: HTTP %d\n", code);
    JSON_DOC(edoc, 2048);
    if (!deserializeJson(edoc, response)) {
      const char *ecode = edoc["error"]["code"] | "";
      dlogf("  エラーコード: %s\n", ecode);
    }
    if (code == 401) {
      access_token = "";  // 次回は、トークンを取り直す
    }
    return "";
  }
  return response;
}

bool contains_keyword(String text, String keyword) {
  if (text.length() == 0 || keyword.length() == 0) {
    return false;
  }
  text.toUpperCase();
  keyword.toUpperCase();
  return text.indexOf(keyword) >= 0;
}

// 前回の確認以降の、新着メールを確認する。アラートにするメールの件数を返す(失敗は -1)
int check_emails() {
  if (WiFi.status() != WL_CONNECTED) {
    dlogln("メール確認: Wi-Fiが接続されていません");
    return -1;
  }
  time_t now;
  if (!epoch_now(now)) {
    dlogln("メール確認: 時刻が同期できていないので、しません");
    return -1;
  }
  if (last_email_check_epoch == 0) {
    last_email_check_epoch = now - 120;  // 最初は、2分前から(ベースと同じ)
  }

  struct tm utc;
  gmtime_r(&last_email_check_epoch, &utc);
  char since[30];
  strftime(since, sizeof(since), "%Y-%m-%dT%H:%M:%SZ", &utc);

  // キーワードを使わないときは、受信時刻だけを取得する(件名や本文は、取得しない)
  bool need_text = ALERT_KEYWORD[0] != '\0';
  String endpoint = String("/users/") + MAILBOX_ADDRESS + "/messages?%24filter=receivedDateTime%20gt%20" + since +
                    (need_text ? "&%24select=subject,bodyPreview,receivedDateTime" : "&%24select=receivedDateTime") +
                    "&%24top=10&%24orderby=receivedDateTime%20desc";
  dlogln("--- メール確認 ---");
  String response = graph_get(endpoint);
  if (response.length() == 0) {
    return -1;
  }
  JSON_DOC(doc, 8192);
  if (deserializeJson(doc, response)) {
    dlogln("メール確認: JSON解析エラー");
    return -1;
  }
  last_email_check_epoch = now;  // 成功したときだけ、進める(失敗したときは、次回に、まとめて確認する)

  JsonArray messages = doc["value"].as<JsonArray>();
  // 確認の処理中に届いたメールは、次の回の結果にも入る。前回の結果にあったメールは、数えない
  String ids[MAIL_TOP];
  int id_count = 0;
  int new_count = 0;
  int seen_count = 0;
  int count = 0;
  for (JsonObject message : messages) {
    String id = message["id"] | "";
    bool seen = false;
    for (int i = 0; i < prev_mail_id_count; i++) {
      if (id.length() > 0 && prev_mail_ids[i] == id) seen = true;
    }
    if (id_count < MAIL_TOP) ids[id_count++] = id;
    if (seen) {
      seen_count++;
      continue;
    }
    new_count++;
    if (!need_text || contains_keyword(message["subject"].as<String>(), ALERT_KEYWORD) ||
        contains_keyword(message["bodyPreview"].as<String>(), ALERT_KEYWORD)) {
      count++;
    }
  }
  for (int i = 0; i < id_count; i++) prev_mail_ids[i] = ids[i];
  prev_mail_id_count = id_count;
  dlogf("新着メール: %d 件(アラート対象 %d 件)\n", new_count, count);
  if (seen_count > 0) {
    dlogf("前回の確認で数えたメール %d 件は、除きました\n", seen_count);
  }
  return count;
}

static void start_ntp() {
  configTime(9 * 3600, 0, "ntp.nict.jp", "time.google.com");  // JST
  ntp_started = true;
}

void setup_wifi_and_time() {
  if (strcmp(WIFI_SSID, "YOUR_WIFI_SSID") == 0) {
    dlogln("secrets.h の WIFI_SSID と WIFI_PASSWORD を、書き換えてください(Wi-Fiなしで続けます)");
    return;
  }
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  Serial.print("Wi-Fi接続中");
  unsigned long t0 = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < WIFI_TIMEOUT_MS) {
    delay(500);
    Serial.print(".");
  }
  dlogln("");
  if (WiFi.status() != WL_CONNECTED) {
    dlogln("Wi-Fiに接続できませんでした(接続できたら、時刻を合わせます)");
    return;
  }
  dlogf("Wi-Fi接続OK  IPアドレス: %s\n", WiFi.localIP().toString().c_str());

  start_ntp();
  t0 = millis();
  time_t t;
  while (!epoch_now(t) && millis() - t0 < NTP_TIMEOUT_MS) {
    delay(500);
  }
  time_synced = epoch_now(t);
  dlogln(time_synced ? "時刻の同期OK" : "時刻を同期できませんでした");
}

void setup() {
  setenv("TZ", "JST-9", 1);  // 異常終了などの再起動の直後も、日本時間で表示する
  tzset();
  Serial.begin(115200);
  delay(500);
  dlogln("");
  dlogln("部屋の状態モニター 開始");
  soak_ready = SOAK_LOG && LittleFS.begin(true);  // 最初の1回は、フォーマットで、数秒かかる
  dlogf("前回の停止の理由: %s\n", reset_reason_text());
  boot_ms = millis();
  buzzer_init();  // 起動の直後に、ブザーを停止の状態(HIGH)にする

  memset(hist_done, 0, sizeof(hist_done));

  Wire.begin(SCD30_SDA_PIN, SCD30_SCL_PIN);
  Wire.setClock(SCD30_I2C_CLOCK_HZ);
  Wire.setTimeOut(SCD30_I2C_TIMEOUT_MS);

  pinMode(7, OUTPUT);
  digitalWrite(7, HIGH);  // 画面の電源
  EPD_GPIOInit();
  Paint_NewImage(ImageBW, EPD_W, EPD_H, SCREEN_ROTATION, WHITE);
  Paint_Clear(WHITE);

  // 公式サンプルと同じ、最初の全画面消去
  EPD_FastMode1Init();
  EPD_Display_Clear();
  EPD_Update();
  EPD_DeepSleep();

  // ブザー、LED、確認ボタン。ブザーは、停止中に HIGH にしておく
  buzzer_idle();
  pinMode(LED_RED_PIN, OUTPUT);
  pinMode(LED_BLUE_PIN, OUTPUT);
  led_off();
  pinMode(ACK_KEY_PIN, INPUT_PULLUP);
  xTaskCreatePinnedToCore(alert_task, "alert", 4096, nullptr, 1, nullptr, 0);  // 別のコア(0)で動かす

  sensor_ready = init_sensor();
  setup_wifi_and_time();
  setup_web();

  mail_enabled = entra_configured();
  dlogln(mail_enabled ? "メール確認: 有効(5分ごと)" : "メール確認: 無効(secrets.h の Entra ID の値が、YOUR_... のままです)");
  last_mail_check_ms = millis() - CHECK_INTERVAL_MS + 20000;  // 起動の約20秒後に、最初の確認をする

  // 起動時に、ブザーとLEDを、短く試す
  if (STARTUP_TEST_MS > 0) {
    dlogln("起動時の確認: ブザーとLEDを、短く動かします");
    buzzer_cmd = 1;
    led_cmd = 1;
    delay(STARTUP_TEST_MS);
    buzzer_cmd = 2;
    led_cmd = 2;
    delay(100);
  }
}

// 通信エラーの表示と、点滅の、開始と終了
static void update_net_error() {
  bool down = WiFi.getMode() == WIFI_STA && WiFi.status() != WL_CONNECTED;
  if (!down) {
    wifi_is_down = false;
  } else if (!wifi_is_down) {
    wifi_is_down = true;
    wifi_down_since_ms = millis();
  }
  bool by_wifi = wifi_is_down && millis() - wifi_down_since_ms >= NET_ERROR_WIFI_MS;
  bool by_mail = mail_fail_streak >= NET_ERROR_MAIL_FAILS;
  // 表示を出したあとは、Wi-Fiがつながり、続けての失敗が解消するまで、消さない
  bool next = net_error ? (down || by_mail) : (by_wifi || by_mail);
  if (next != net_error) {
    net_error = next;
    net_led_muted = false;
    if (!alert_active) force_refresh = true;
    if (net_error) {
      dlogf("通信エラーを表示します(%s)\n", by_wifi ? "Wi-Fiの切断" : "メール確認の失敗");
    } else {
      dlogln("通信エラーが解消しました");
    }
  }
  net_led_blink = net_error && !net_led_muted && !alert_active;
}

void loop() {
  time_t t;
  time_synced = epoch_now(t);

  handle_serial();
  handle_key();
  if (SOAK_LOG && web_started) {
    web.handleClient();
  }
  if (SOAK_LOG && millis() - last_soak_status_ms >= SOAK_STATUS_MS) {
    last_soak_status_ms = millis();
    soak_status();
  }
  if (alert_active && millis() - alert_start_ms >= ALERT_SCREEN_MS) {
    stop_alert("15分の上限");
  }

  poll_sensor();
  update_slot();

  if (refresh_due()) {
    refresh_screen();
  }

  // メール確認(5分ごと)。画面の更新のあとに行う。新着があれば、アラートを開始する
  if (mail_enabled && millis() - last_mail_check_ms >= CHECK_INTERVAL_MS) {
    last_mail_check_ms = millis();
    int n = check_emails();
    if (n < 0) {
      mail_fail_count++;
      mail_fail_streak++;
    } else {
      mail_ok_count++;
      mail_fail_streak = 0;
    }
    if (n > 0) {
      start_alert("新着メール");
    }
  }

  // Wi-Fiが切れた、復帰した、という変化を、ログに残す(連続運転の検証用)
  static bool wifi_prev = true;
  if (WiFi.getMode() == WIFI_STA) {
    bool wifi_now = WiFi.status() == WL_CONNECTED;
    if (wifi_now != wifi_prev) {
      wifi_prev = wifi_now;
      if (wifi_now) {
        dlogf("Wi-Fi: 復帰しました(電波 %d dBm)\n", WiFi.RSSI());
        if (mail_enabled && (net_error || mail_fail_streak > 0)) {
          last_mail_check_ms = millis() - CHECK_INTERVAL_MS + MAIL_RECHECK_MS;  // 5分を待たずに、確認し直す
        }
      } else {
        dlogln("Wi-Fi: 切れました");
      }
    }
  }

  // Wi-Fiが切れていたら、30秒おきに、再接続を試す
  if (WiFi.getMode() == WIFI_STA && WiFi.status() != WL_CONNECTED && millis() - last_wifi_try >= 30000) {
    last_wifi_try = millis();
    wifi_reconnect_count++;
    WiFi.reconnect();
  }

  // 起動のときに、Wi-Fiにつながらなかった場合: つながったら、時刻合わせと、ログの公開を始める
  if (WiFi.getMode() == WIFI_STA && WiFi.status() == WL_CONNECTED) {
    if (!ntp_started) {
      start_ntp();
      ntp_waiting = true;
    }
    if (SOAK_LOG && soak_ready && !web_started) {
      setup_web();
    }
  }
  if (ntp_waiting && time_synced) {
    ntp_waiting = false;
    dlogln("時刻の同期OK");
  }

  update_net_error();
  delay(50);
}
