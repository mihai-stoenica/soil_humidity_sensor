#include "command_utils.h"
#include "mqtt_utils.h"

enum class CmdPhase {
  IDLE,
  WATERING,
  COOLDOWN
};

struct ActiveCommand {
  int pin = -1;
  unsigned long endTime = 0;
  CmdPhase phase = CmdPhase::IDLE;

  int durationSec = 0;
  int delaySec = 0;
  int stepsLeft = 0;

  int64_t presetId = -1;
  String triggerType = "";
};

ActiveCommand activeCmd;

static int commandToPin(int command) {
  switch (command) {
    case 1:
      return Config::PUMP_PIN;
    default:
      return -1;
  }
}

static bool executeCommand(int command, int duration, int steps, int delaySec, int64_t presetId, const String& triggerType) {
  if (activeCmd.phase != CmdPhase::IDLE) {
    Serial.println("A command is already active. Ignoring new command.");
    return false;
  }

  if (duration <= 0 || steps <= 0) {
    Serial.println("Invalid duration or steps. Ignoring command.");
    return false;
  }

  int pin = commandToPin(command);

  if (pin == -1) {
    Serial.println("Invalid command. Ignoring.");
    return false;
  }

  pinMode(pin, OUTPUT);
  digitalWrite(pin, HIGH);

  activeCmd.pin = pin;
  activeCmd.durationSec = duration;
  activeCmd.delaySec = delaySec;
  activeCmd.stepsLeft = steps;
  activeCmd.presetId = presetId;
  activeCmd.triggerType = triggerType;
  activeCmd.phase = CmdPhase::WATERING;
  activeCmd.endTime = millis() + (duration * 1000UL);

  Serial.printf("START: Pin %d ON for %d s. Steps: %d, Delay: %d s, Preset: %lld, Trigger: %s\n",
                pin, duration, steps, delaySec, (long long)presetId, triggerType.c_str());

  return true;
}

void handleCommand(const String& json) {
  JsonDocument doc;

  DeserializationError error = deserializeJson(doc, json);
  if (error) {
    Serial.println("JSON parse failed");
    return;
  }

  int command = doc["command"] | -1;
  int duration = doc["duration"] | 0;
  String pattern = doc["pattern"] | "";
  int64_t presetId = doc["presetId"] | (int64_t)-1;
  String triggerType = doc["triggerType"] | "";

  if (pattern.equalsIgnoreCase("continuous")) {
    executeCommand(command, duration, 1, 0, presetId, triggerType);
    Serial.println("Pattern cont");
  } else if (pattern.equalsIgnoreCase("step")) {
    int steps = doc["steps"] | 1;
    int delaySec = doc["delay"] | 0;
    executeCommand(command, duration, steps, delaySec, presetId, triggerType);
    Serial.println("Pattern step");
  } else {
    Serial.println("Unknown pattern. Ignoring command.");
  }
}

void commandLoop() {
  if (activeCmd.phase == CmdPhase::IDLE) return;

  if ((long)(millis() - activeCmd.endTime) < 0) return;

  switch (activeCmd.phase) {
    case CmdPhase::WATERING:
      digitalWrite(activeCmd.pin, LOW);
      Serial.printf("STOP: Pin %d OFF\n", activeCmd.pin);

      activeCmd.stepsLeft--;

      if (activeCmd.stepsLeft > 0) {
        activeCmd.phase = CmdPhase::COOLDOWN;
        activeCmd.endTime = millis() + (activeCmd.delaySec * 1000UL);
        Serial.printf("Cooldown for %d s. Steps left: %d\n", activeCmd.delaySec, activeCmd.stepsLeft);
      } else {
        int64_t finishedPresetId = activeCmd.presetId;
        String finishedTriggerType = activeCmd.triggerType;

        activeCmd.phase = CmdPhase::IDLE;
        activeCmd.presetId = -1;
        activeCmd.triggerType = "";
        Serial.println("Command completed.");

        if (finishedPresetId > 0 && finishedTriggerType.length() > 0) {
          sendWateringCompletion(finishedPresetId, finishedTriggerType);
        }
      }
      break;

    case CmdPhase::COOLDOWN:
      digitalWrite(activeCmd.pin, HIGH);
      activeCmd.phase = CmdPhase::WATERING;
      activeCmd.endTime = millis() + (activeCmd.durationSec * 1000UL);
      Serial.printf("START: Pin %d ON for %d s. Steps left: %d\n",
                    activeCmd.pin, activeCmd.durationSec, activeCmd.stepsLeft);
      break;

    default:
      break;
  }
}

bool isCommandActive() {
  return activeCmd.phase != CmdPhase::IDLE;
}
