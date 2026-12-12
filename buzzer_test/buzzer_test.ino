/*
  ブザー単体の動作確認
  CrowPanel 5.79" E-Paper(ESP32-S3)+ 9012駆動のパッシブブザーモジュール
  配線: ブザー VCC → 3V3、IO → GPIO18、GND → GND
  Arduino IDE: ESP32S3 Dev Module / USB CDC On Boot: Disabled(シリアルは 115200bps)
*/

static const int BUZZER_PIN = 18;

// 9012(PNP)駆動なら停止中は HIGH(想定)。停止中にも鳴る・熱を持つ場合は false にして試す
static const bool BUZZER_IDLE_HIGH = true;

// ブザーのピンは、起動時に1回だけ LEDC(PWM)につなぎ、そのあとは切り離さない。
// tone() と noTone() は使わない(noTone() の後始末は別のタスクで後から実行されるため、直後に pinMode() すると、
// 同じメモリを2回解放して、異常終了することがあった)
static const uint8_t BUZZER_BITS = 10;

void buzzer_idle() {
  ledcWrite(BUZZER_PIN, BUZZER_IDLE_HIGH ? (1 << BUZZER_BITS) - 1 : 0);
}

// 起動時に1回だけ呼ぶ
void buzzer_init() {
  pinMode(BUZZER_PIN, OUTPUT);
  digitalWrite(BUZZER_PIN, BUZZER_IDLE_HIGH ? HIGH : LOW);
  ledcAttach(BUZZER_PIN, 1000, BUZZER_BITS);
  buzzer_idle();
}

void beep(unsigned int freq, unsigned long ms) {
  ledcWriteTone(BUZZER_PIN, freq);
  delay(ms);
  buzzer_idle();
}

void run_sequence(int round_no) {
  Serial.printf("[%d] 無音(3秒)\n", round_no);
  buzzer_idle();
  Serial.printf("  停止中のピンの値 = %d(期待: %d)\n", digitalRead(BUZZER_PIN), BUZZER_IDLE_HIGH ? 1 : 0);
  delay(3000);

  Serial.printf("[%d] 2kHz を 3回\n", round_no);
  for (int i = 0; i < 3; i++) {
    beep(2000, 300);
    delay(300);
  }

  Serial.printf("[%d] 周波数の比較(500, 1000, 2000, 3000, 4000Hz)\n", round_no);
  const unsigned int freqs[] = {500, 1000, 2000, 3000, 4000};
  for (unsigned int f : freqs) {
    Serial.printf("  %u Hz\n", f);
    beep(f, 600);
    delay(400);
  }

  buzzer_idle();
  Serial.printf("[%d] 終了。停止中のピンの値 = %d\n", round_no, digitalRead(BUZZER_PIN));
}

void setup() {
  Serial.begin(115200);
  delay(500);
  buzzer_init();
  Serial.println();
  Serial.println("ブザー単体テスト開始");
}

void loop() {
  static int round_no = 0;
  run_sequence(++round_no);
  delay(10000);  // 10秒おきに繰り返す
}
