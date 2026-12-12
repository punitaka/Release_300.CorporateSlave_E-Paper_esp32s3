/*
  ブザー、LED、EXITボタンの、配線の確認(メールの機能は、入っていない)
  CrowPanel 5.79" E-Paper(ESP32-S3)
  配線: ブザー IO → GPIO18、VCC → 3V3、GND → GND(9012駆動。LOWで鳴る。停止中は HIGH)
        LED1 → 220Ω → GPIO17、LED2 → 220Ω → GPIO21、LEDの共通(中央の足)→ GND(共通カソード。HIGHで点灯)
        確認ボタン: 基板の「EXIT」(GPIO1)。押すと LOW

  動き:
  1. 起動すると、LED1(GPIO17)を1秒、LED2(GPIO21)を1秒、点灯する。そのあと、ブザーが約0.5秒、鳴る
  2. そのあと、EXITボタンを押すと、アラートの動きになる: LED1とLED2が交互に点滅し、ブザーが短く鳴り続ける
     もう一度、EXITボタンを押すと、止まる
  シリアルモニタには、何が起きたかが出る。LED1とLED2が、それぞれ何色かを、確認する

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

static const int BUZZER_PIN = 18;
static const int LED1_PIN = 17;
static const int LED2_PIN = 21;
static const int KEY_PIN = 1;

static bool alert_on = false;
static bool buzzing = false;  // いま、ブザーが鳴っているか(状態が変わるときだけ、音を出す・止める)
static unsigned long alert_t0 = 0;
static bool key_down = false;
static unsigned long key_ms = 0;

// ブザーのピンは、起動時に1回だけ LEDC(PWM)につなぎ、そのあとは切り離さない。
// tone() と noTone() は使わない(noTone() の後始末は別のタスクで後から実行されるため、直後に pinMode() すると、
// 同じメモリを2回解放して、異常終了することがあった)
static const uint8_t BUZZER_BITS = 10;

void buzzer_idle() {
  ledcWrite(BUZZER_PIN, (1 << BUZZER_BITS) - 1);  // 停止中は HIGH(LOWで鳴るモジュール)
}

// 起動時に1回だけ呼ぶ
void buzzer_init() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, HIGH);
  ledcAttach(BUZZER_PIN, 1000, BUZZER_BITS);
  buzzer_idle();
}

void leds_off() {
  digitalWrite(LED1_PIN, LOW);
  digitalWrite(LED2_PIN, LOW);
}

void setup() {
  Serial.begin(115200);
  buzzer_init();
  pinMode(LED1_PIN, OUTPUT);
  pinMode(LED2_PIN, OUTPUT);
  leds_off();
  pinMode(KEY_PIN, INPUT_PULLUP);
  delay(500);
  Serial.println();
  Serial.println("配線の確認を始めます");

  Serial.println("LED1(GPIO17)を点灯: 何色ですか?");
  digitalWrite(LED1_PIN, HIGH);
  delay(1000);
  leds_off();
  delay(300);

  Serial.println("LED2(GPIO21)を点灯: 何色ですか?");
  digitalWrite(LED2_PIN, HIGH);
  delay(1000);
  leds_off();
  delay(300);

  Serial.println("ブザーを鳴らします(2kHz、約0.5秒)");
  ledcWriteTone(BUZZER_PIN, 2000);
  delay(500);
  buzzer_idle();

  Serial.println("EXITボタンを押すと、アラートの動きになります。もう一度押すと、止まります");
}

void loop() {
  unsigned long now = millis();

  // EXITボタン(押すと LOW)。40ms以内のちらつきは、無視する
  bool pressed = digitalRead(KEY_PIN) == LOW;
  if (pressed != key_down && now - key_ms >= 40) {
    key_ms = now;
    key_down = pressed;
    if (pressed) {
      alert_on = !alert_on;
      alert_t0 = now;
      Serial.println(alert_on ? "アラートの動きを始めます" : "止めます");
      if (!alert_on) {
        leds_off();
        buzzer_idle();
        buzzing = false;
      }
    }
  }

  if (alert_on) {
    unsigned long t = now - alert_t0;
    bool phase = (t / 400) % 2 == 0;  // 400msごとに、LED1とLED2を、入れ替える
    digitalWrite(LED1_PIN, phase ? HIGH : LOW);
    digitalWrite(LED2_PIN, phase ? LOW : HIGH);
    // ブザー: 200ms 鳴って、800ms 止まる(1秒周期)
    bool want = (t % 1000) < 200;
    if (want != buzzing) {
      buzzing = want;
      if (want) {
        ledcWriteTone(BUZZER_PIN, 1500);
      } else {
        buzzer_idle();
      }
    }
  }
  delay(5);
}
