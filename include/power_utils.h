#pragma once

#include <Arduino.h>

void initPower();
bool isUsbPowered();
float readBatteryVoltage();
int batteryVoltageToPercent(float v);
bool isButtonWakeup();
bool isScheduledWakeDue();
void markScheduledWakeCompleted();
void enterBatteryDeepSleep();
