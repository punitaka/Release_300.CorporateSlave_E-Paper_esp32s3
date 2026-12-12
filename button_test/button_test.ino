/*
  ボタンの確認(どのボタンが、どのGPIOか)
  CrowPanel 5.79" E-Paper(ESP32-S3)の、基板のボタンを、1つずつ押して、シリアルモニタに出る名前を見る。
  公式のキーのサンプルから: MENU(HOME)=GPIO2、EXIT=GPIO1、上(PRV)=GPIO6、下(NEXT)=GPIO4、決定(OK)=GPIO5
  押すと LOW になる(外付けのプルアップがある)。どのボタンが「決定(OK)」かを、確認するための試験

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

struct Key {
  int pin;
  const char *name;
  bool down;
  unsigned long t;
};

static Key keys[] = {
  {2, "MENU(HOME)", false, 0},
  {1, "EXIT", false, 0},
  {6, "上(PRV)", false, 0},
  {4, "下(NEXT)", false, 0},
  {5, "決定(OK)", false, 0},
};
static const int KEY_COUNT = sizeof(keys) / sizeof(keys[0]);

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("ボタンの確認を始めます。ボタンを、1つずつ、押してください");
  Serial.println("(ロータリースイッチは、上に回す、下に回す、押し込む、の3つの動きがあります)");
  for (int i = 0; i < KEY_COUNT; i++) {
    pinMode(keys[i].pin, INPUT_PULLUP);
  }
}

void loop() {
  unsigned long now = millis();
  for (int i = 0; i < KEY_COUNT; i++) {
    bool pressed = digitalRead(keys[i].pin) == LOW;
    if (pressed != keys[i].down && now - keys[i].t >= 40) {
      keys[i].t = now;
      keys[i].down = pressed;
      Serial.printf("%s: %s (GPIO%d)\n", pressed ? "押した" : "離した", keys[i].name, keys[i].pin);
    }
  }
  delay(5);
}
