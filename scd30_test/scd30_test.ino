/*
  SCD30 単体の動作確認
  CrowPanel 5.79" E-Paper(ESP32-S3)+ Grove SCD30(I2C)
  配線: SCD30 SDA → GPIO14、SCL → GPIO9、VCC → 3V3、GND → GND
  ライブラリ: "Sensirion I2C SCD30"(依存: "Sensirion Core")
  Arduino IDE: ESP32S3 Dev Module / USB CDC On Boot: Disabled(シリアルは 115200bps)
*/

#include <Arduino.h>  
#include <SensirionI2cScd30.h>
#include <Wire.h>

// SensirionCore の NO_ERROR の定義に合わせる(ライブラリのサンプルと同じ)
#ifdef NO_ERROR
#undef NO_ERROR
#endif
#define NO_ERROR 0

static const int SCD30_SDA_PIN = 14;             
static const int SCD30_SCL_PIN = 9;              
static const uint32_t SCD30_I2C_CLOCK_HZ = 50000;  // Sensirion推奨は50kHz以下
static const uint16_t SCD30_I2C_TIMEOUT_MS = 200;  // クロックストレッチは最大150ms

SensirionI2cScd30 sensor;
static char errorMessage[64];
static bool sensor_ready = false;
static unsigned long last_init_try = 0;
static unsigned long last_data_ms = 0;
static unsigned long read_count = 0;

// I2Cの開始前に、信号線がGNDにショートしていないかを確認する
void check_lines() {
  pinMode(SCD30_SDA_PIN, INPUT_PULLUP);
  pinMode(SCD30_SCL_PIN, INPUT_PULLUP);
  delay(10);
  Serial.printf("信号線の状態(待機時は両方 1 のはず): SDA=%d SCL=%d\n", digitalRead(SCD30_SDA_PIN), digitalRead(SCD30_SCL_PIN));
}

void scan_i2c() {
  Serial.println("I2Cスキャン(見つかったアドレス):");
  int found = 0;
  uint8_t code61 = 255;
  for (uint8_t addr = 1; addr < 127; addr++) {
    Wire.beginTransmission(addr);
    uint8_t code = Wire.endTransmission();
    if (addr == 0x61) {
      code61 = code;
    }
    if (code == 0) {
      Serial.printf("  0x%02X\n", addr);
      found++;
    }
  }
  if (found == 0) {
    Serial.println("  なし(配線、電源、プルアップを確認)");
  }
  // 0:応答あり、2:アドレスに応答なし、3:データに応答なし、5:タイムアウト
  Serial.printf("  0x61への応答コード = %u\n", code61);
}

bool report_error(const char* where, int16_t err) {
  if (err == NO_ERROR) {
    return false;
  }
  errorToString(err, errorMessage, sizeof errorMessage);
  Serial.printf("エラー %s: %s\n", where, errorMessage);
  return true;
}

bool init_sensor() {
  last_init_try = millis();
  sensor.begin(Wire, SCD30_I2C_ADDR_61);
  sensor.stopPeriodicMeasurement();  // 前回の測定が続いていても確実に止める(失敗は無視)

  int8_t serialNumber[32] = {0};
  if (report_error("readSerialNumber", sensor.readSerialNumber(serialNumber, 32))) {
    return false;
  }
  Serial.printf("シリアル番号: %s\n", (const char*)serialNumber);

  uint8_t major = 0;
  uint8_t minor = 0;
  if (report_error("readFirmwareVersion", sensor.readFirmwareVersion(major, minor))) {
    return false;
  }
  Serial.printf("ファームウェア: %u.%u\n", major, minor);

  // センサーの不揮発メモリに保存されている設定を表示する(読むだけで、変更はしない)
  uint16_t value = 0;
  if (!report_error("getMeasurementInterval", sensor.getMeasurementInterval(value))) {
    Serial.printf("測定間隔: %u 秒(初期値は2秒)\n", value);
  }
  if (!report_error("getTemperatureOffset", sensor.getTemperatureOffset(value))) {
    Serial.printf("温度オフセット: %.2f C(初期値は0)\n", value / 100.0);
  }
  if (!report_error("getAutoCalibrationStatus", sensor.getAutoCalibrationStatus(value))) {
    Serial.printf("自動校正(ASC): %s\n", value ? "有効" : "無効");
  }
  if (!report_error("getAltitudeCompensation", sensor.getAltitudeCompensation(value))) {
    Serial.printf("高度補正: %u m(初期値は0)\n", value);
  }

  if (report_error("startPeriodicMeasurement", sensor.startPeriodicMeasurement(0))) {
    return false;
  }
  Serial.printf("[%lu ms] 測定開始\n", millis());
  last_data_ms = millis();
  return true;
}

void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println();
  Serial.println("SCD30単体テスト開始");

  delay(2500);  // SCD30の起動時間(2秒未満)を待つ
  check_lines();

  Wire.begin(SCD30_SDA_PIN, SCD30_SCL_PIN);
  Wire.setClock(SCD30_I2C_CLOCK_HZ);
  Wire.setTimeOut(SCD30_I2C_TIMEOUT_MS);

  scan_i2c();
  sensor_ready = init_sensor();
}

void loop() {
  if (!sensor_ready) {
    if (millis() - last_init_try >= 5000) {
      Serial.printf("[%lu ms] センサーの初期化を再試行\n", millis());
      scan_i2c();
      sensor_ready = init_sensor();
    }
    delay(100);
    return;
  }

  uint16_t dataReady = 0;
  if (report_error("getDataReady", sensor.getDataReady(dataReady))) {
    delay(1000);
    return;
  }

  if (dataReady) {
    float co2 = 0.0;
    float temperature = 0.0;
    float humidity = 0.0;
    if (!report_error("readMeasurementData", sensor.readMeasurementData(co2, temperature, humidity))) {
      read_count++;
      last_data_ms = millis();
      Serial.printf("[%lu] (%lu ms) CO2 %.0f ppm / 温度 %.1f C / 湿度 %.1f %%\n", read_count, millis(), co2, temperature, humidity);
    }
  } else if (millis() - last_data_ms > 10000) {
    Serial.println("10秒以上、測定値が準備できていません");
    last_data_ms = millis();
  }
  delay(500);
}
