#include "power_utils.h"
#include "config.h"
#include <driver/gpio.h>
#include <driver/rtc_io.h>
#include <esp_sleep.h>
#include <sys/time.h>

RTC_DATA_ATTR static uint64_t nextWakeTargetUs = 0;

static constexpr float BAT_VOLT_TABLE[] = {3.30f, 3.60f, 3.70f, 3.75f, 3.80f, 3.85f, 3.90f, 3.95f, 4.00f, 4.10f, 4.20f};
static constexpr int BAT_PCT_TABLE[]    = {    0,     5,    15,    25,    40,    55,    65,    70,    80,    90,   100};
static constexpr int BAT_TABLE_SIZE     = sizeof(BAT_VOLT_TABLE) / sizeof(BAT_VOLT_TABLE[0]);

static uint64_t getRtcTimeUs() {
  struct timeval tv;
  gettimeofday(&tv, nullptr);
  return (uint64_t)tv.tv_sec * 1000000ULL + (uint64_t)tv.tv_usec;
}

float readBatteryVoltage() {
  pinMode(Config::BAT_CTRL_PIN, OUTPUT);
  digitalWrite(Config::BAT_CTRL_PIN, LOW);
  delay(25);

  uint32_t sumMv = 0;
  constexpr int SAMPLES = 16;
  for (int i = 0; i < SAMPLES; i++) {
    sumMv += analogReadMilliVolts(Config::BAT_ADC_PIN);
    delay(2);
  }

  pinMode(Config::BAT_CTRL_PIN, INPUT);

  float vAdc = (sumMv / (float)SAMPLES) / 1000.0f;
  return vAdc * Config::BAT_DIVIDER_RATIO;
}

int batteryVoltageToPercent(float v) {
  if (v <= BAT_VOLT_TABLE[0]) return 0;
  if (v >= BAT_VOLT_TABLE[BAT_TABLE_SIZE - 1]) return 100;
  for (int i = 1; i < BAT_TABLE_SIZE; i++) {
    if (v <= BAT_VOLT_TABLE[i]) {
      float t = (v - BAT_VOLT_TABLE[i - 1]) / (BAT_VOLT_TABLE[i] - BAT_VOLT_TABLE[i - 1]);
      return (int)(BAT_PCT_TABLE[i - 1] + t * (BAT_PCT_TABLE[i] - BAT_PCT_TABLE[i - 1]) + 0.5f);
    }
  }
  return 100;
}

void initPower() {
  pinMode(Config::BAT_CTRL_PIN, INPUT);
  analogReadResolution(12);
  analogSetPinAttenuation(Config::PG_PIN, ADC_11db);
  analogSetPinAttenuation(Config::BAT_ADC_PIN, ADC_11db);

  esp_sleep_wakeup_cause_t cause = esp_sleep_get_wakeup_cause();
  bool usb = isUsbPowered();
  const char* modeStr = usb ? "USB Powered" : "Battery Powered";

  switch (cause) {
    case ESP_SLEEP_WAKEUP_EXT0:
      Serial.printf("\n[POWER] Woke up from Deep Sleep via BUTTON press (%s)\n", modeStr);
      break;
    case ESP_SLEEP_WAKEUP_TIMER:
      Serial.printf("\n[POWER] Woke up from Deep Sleep via SCHEDULED TIMER (%s)\n", modeStr);
      break;
    default:
      Serial.printf("\n[POWER] Cold boot / Reset (%s)\n", modeStr);
      break;
  }
  if (!usb) {
    float batV = readBatteryVoltage();
    int batPct = batteryVoltageToPercent(batV);
    Serial.printf("[POWER] Battery: %.2f V (%d%%)\n", batV, batPct);
  }
}

bool isUsbPowered() {
  pinMode(Config::PG_PIN, INPUT_PULLUP);
  rtc_gpio_pullup_en((gpio_num_t)Config::PG_PIN);
  rtc_gpio_pulldown_dis((gpio_num_t)Config::PG_PIN);
  delayMicroseconds(500);

  uint32_t sumMv = 0;
  constexpr int SAMPLES = 4;
  for (int i = 0; i < SAMPLES; i++) {
    sumMv += analogReadMilliVolts(Config::PG_PIN);
    delayMicroseconds(100);
  }

  rtc_gpio_pullup_dis((gpio_num_t)Config::PG_PIN);
  pinMode(Config::PG_PIN, INPUT);

  int avgMv = sumMv / SAMPLES;
  return (avgMv < Config::USB_PG_THRESHOLD_MV);
}

bool isButtonWakeup() {
  return esp_sleep_get_wakeup_cause() == ESP_SLEEP_WAKEUP_EXT0;
}

bool isScheduledWakeDue() {
  if (nextWakeTargetUs == 0) return true;
  return getRtcTimeUs() >= nextWakeTargetUs;
}

void markScheduledWakeCompleted() {
  uint64_t nowUs = getRtcTimeUs();
  if (nextWakeTargetUs == 0) {
    nextWakeTargetUs = nowUs + Config::BATTERY_SLEEP_INTERVAL_US;
  } else {
    while (nextWakeTargetUs <= nowUs) {
      nextWakeTargetUs += Config::BATTERY_SLEEP_INTERVAL_US;
    }
  }
}

void enterBatteryDeepSleep() {
  uint64_t nowUs = getRtcTimeUs();
  if (nextWakeTargetUs <= nowUs) {
    markScheduledWakeCompleted();
  }
  uint64_t sleepUs = nextWakeTargetUs - nowUs;

  while (digitalRead(Config::BUTTON_PIN) == LOW) {
    delay(10);
  }

  Serial.printf("[POWER] Entering Deep Sleep for %llu seconds (or until button press)...\n", sleepUs / 1000000ULL);
  Serial.flush();

  pinMode(Config::PUMP_PIN, OUTPUT);
  digitalWrite(Config::PUMP_PIN, LOW);
  pinMode(Config::BAT_CTRL_PIN, INPUT);

  int offLevel = (Config::TFT_BL_ON_LEVEL == HIGH) ? 0 : 1;
  gpio_num_t blPin = (gpio_num_t)Config::TFT_BLK_PIN;
  gpio_hold_dis(blPin);
  rtc_gpio_hold_dis(blPin);
  rtc_gpio_init(blPin);
  rtc_gpio_set_direction(blPin, RTC_GPIO_MODE_OUTPUT_ONLY);
  rtc_gpio_set_level(blPin, offLevel);
  rtc_gpio_hold_en(blPin);

  esp_sleep_enable_timer_wakeup(sleepUs);
  esp_sleep_enable_ext0_wakeup((gpio_num_t)Config::BUTTON_PIN, 0);
  esp_deep_sleep_start();
}
