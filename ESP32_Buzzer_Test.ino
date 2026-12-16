#include <Arduino.h>
#include <Wire.h>
#include <U8g2lib.h>

namespace {

constexpr int OLED_SDA_PIN = 21;
constexpr int OLED_SCL_PIN = 22;
constexpr uint8_t OLED_I2C_ADDR = 0x3C;

constexpr int TOUCH_DO_PIN = 27;
constexpr int BUZZER_PIN = 25;

constexpr unsigned long TOUCH_DEBOUNCE_MS = 35;
constexpr unsigned long HOLD_SWITCH_MS = 700;
constexpr unsigned long FRAME_INTERVAL_MS = 40;

enum class TestMode : uint8_t {
  FreqSweep = 0,
  Melody = 1,
  TouchBeep = 2,
  SfxShowcase = 3,
  Muted = 4,
  Count = 5
};

struct NoteStep {
  uint16_t freq;
  uint16_t durMs;
};

// Catchy chiptune melody tuned to 1.5kHz - 3.6kHz where 13x13mm ceramic piezos are loudest
constexpr NoteStep MELODY_NOTES[] = {
    {2637, 130}, {2637, 130}, {0, 110},    {2637, 130},
    {0, 110},    {2093, 130}, {2637, 180}, {0, 90},
    {3136, 260}, {0, 220},    {1568, 240}, {0, 220},
    {2093, 170}, {0, 110},    {1568, 170}, {0, 110},
    {1319, 170}, {0, 110},    {1760, 160}, {1976, 160},
    {1865, 130}, {1760, 160}, {1568, 160}, {2637, 150},
    {3136, 150}, {3520, 190}, {0, 220}
};
constexpr size_t MELODY_LEN = sizeof(MELODY_NOTES) / sizeof(MELODY_NOTES[0]);

constexpr uint16_t SCALE_NOTES[] = {2093, 2349, 2637, 2794, 3136, 3520, 3951, 4186};
constexpr const char* SCALE_NAMES[] = {"C7", "D7", "E7", "F7", "G7", "A7", "B7", "C8"};
constexpr size_t SCALE_LEN = sizeof(SCALE_NOTES) / sizeof(SCALE_NOTES[0]);

U8G2_SH1106_128X64_NONAME_F_HW_I2C display(U8G2_R0, U8X8_PIN_NONE);

TestMode currentMode = TestMode::FreqSweep;
uint32_t activeFreq = 0;
uint32_t sweepFreq = 500;
int32_t sweepStep = 100;
unsigned long lastSweepMs = 0;

size_t melodyIdx = 0;
unsigned long noteUntilMs = 0;

size_t scaleIdx = 0;
const char* sfxLabel = "READY";
unsigned long sfxStepAtMs = 0;
uint8_t sfxPhase = 0;
uint8_t sfxSubStep = 0;

int lastRawTouch = LOW;
int stableTouch = LOW;
unsigned long lastTouchChangeMs = 0;
unsigned long touchDownMs = 0;
bool holdHandled = false;

unsigned long lastFrameMs = 0;

void setBuzzerFreq(uint32_t freq) {
  if (activeFreq != freq) {
    activeFreq = freq;
    ledcWriteTone(BUZZER_PIN, freq);
  }
}

const char* modeName(TestMode mode) {
  switch (mode) {
    case TestMode::FreqSweep:   return "1/5 FREQ SWEEP";
    case TestMode::Melody:      return "2/5 MELODY";
    case TestMode::TouchBeep:   return "3/5 TOUCH PIANO";
    case TestMode::SfxShowcase: return "4/5 TIMER & SFX";
    case TestMode::Muted:       return "5/5 MUTED";
    default:                    return "BUZZER";
  }
}

void enterMode(TestMode mode, unsigned long nowMs) {
  currentMode = mode;
  setBuzzerFreq(0);
  sweepFreq = 500;
  sweepStep = 100;
  lastSweepMs = nowMs;
  melodyIdx = 0;
  noteUntilMs = nowMs;
  sfxPhase = 0;
  sfxSubStep = 0;
  sfxStepAtMs = nowMs;

  Serial.print(F("[MODE] "));
  Serial.println(modeName(currentMode));
}

void nextMode(unsigned long nowMs) {
  uint8_t idx = (static_cast<uint8_t>(currentMode) + 1) % static_cast<uint8_t>(TestMode::Count);
  enterMode(static_cast<TestMode>(idx), nowMs);
}

void pollTouch(unsigned long nowMs) {
  int raw = digitalRead(TOUCH_DO_PIN);
  if (raw != lastRawTouch) {
    lastRawTouch = raw;
    lastTouchChangeMs = nowMs;
  }

  if ((nowMs - lastTouchChangeMs) >= TOUCH_DEBOUNCE_MS && raw != stableTouch) {
    stableTouch = raw;
    if (stableTouch == HIGH) {
      touchDownMs = nowMs;
      holdHandled = false;

      if (currentMode == TestMode::TouchBeep) {
        uint16_t f = SCALE_NOTES[scaleIdx];
        setBuzzerFreq(f);
        Serial.print(F("[TOUCH NOTE] "));
        Serial.print(SCALE_NAMES[scaleIdx]);
        Serial.print(F(" -> "));
        Serial.print(f);
        Serial.println(F(" Hz"));
      }
    } else {
      if (currentMode == TestMode::TouchBeep) {
        setBuzzerFreq(0);
        if (!holdHandled) {
          scaleIdx = (scaleIdx + 1) % SCALE_LEN;
        }
      } else if (!holdHandled) {
        nextMode(nowMs);
      }
    }
  }

  if (stableTouch == HIGH && !holdHandled && (nowMs - touchDownMs) >= HOLD_SWITCH_MS) {
    holdHandled = true;
    if (currentMode == TestMode::TouchBeep) {
      nextMode(nowMs);
    } else {
      enterMode(TestMode::Muted, nowMs);
    }
  }
}

void pollSerial(unsigned long nowMs) {
  while (Serial.available() > 0) {
    char c = static_cast<char>(Serial.read());
    if (c >= '1' && c <= '5') {
      enterMode(static_cast<TestMode>(c - '1'), nowMs);
    } else if (c == 'n' || c == 'N') {
      nextMode(nowMs);
    } else if (c == 'm' || c == 'M') {
      enterMode(TestMode::Muted, nowMs);
    } else if (c == 'f' || c == 'F') {
      int hz = Serial.parseInt();
      if (hz >= 0 && hz <= 15000) {
        currentMode = TestMode::TouchBeep;
        setBuzzerFreq(static_cast<uint32_t>(hz));
        Serial.print(F("[SERIAL] Playing fixed freq: "));
        Serial.print(hz);
        Serial.println(F(" Hz"));
      }
    }
  }
}

void updateBuzzerAudio(unsigned long nowMs) {
  if (currentMode == TestMode::FreqSweep) {
    if ((nowMs - lastSweepMs) >= 85) {
      lastSweepMs = nowMs;
      setBuzzerFreq(sweepFreq);
      sweepFreq += sweepStep;
      if (sweepFreq >= 5000) {
        sweepFreq = 5000;
        sweepStep = -100;
      } else if (sweepFreq <= 500) {
        sweepFreq = 500;
        sweepStep = 100;
      }
    }
  } else if (currentMode == TestMode::Melody) {
    if (nowMs >= noteUntilMs) {
      const NoteStep& n = MELODY_NOTES[melodyIdx];
      setBuzzerFreq(n.freq);
      noteUntilMs = nowMs + n.durMs;
      melodyIdx = (melodyIdx + 1) % MELODY_LEN;
    }
  } else if (currentMode == TestMode::SfxShowcase) {
    if (nowMs >= sfxStepAtMs) {
      if (sfxPhase == 0) {
        // Timer Done 3-beep alarm
        sfxLabel = "TIMER ALARM";
        uint16_t freqs[] = {3136, 0, 3136, 0, 3136, 0, 0};
        uint16_t durs[]  = {120, 90, 120, 90, 220, 500, 100};
        setBuzzerFreq(freqs[sfxSubStep]);
        sfxStepAtMs = nowMs + durs[sfxSubStep];
        sfxSubStep++;
        if (sfxSubStep >= 7) { sfxSubStep = 0; sfxPhase = 1; }
      } else if (sfxPhase == 1) {
        // Arcade Jump chirp
        sfxLabel = "GAME JUMP";
        if (sfxSubStep < 8) {
          setBuzzerFreq(1400 + sfxSubStep * 260);
          sfxStepAtMs = nowMs + 28;
          sfxSubStep++;
        } else {
          setBuzzerFreq(0);
          sfxStepAtMs = nowMs + 450;
          sfxSubStep = 0;
          sfxPhase = 2;
        }
      } else if (sfxPhase == 2) {
        // Coin pickup
        sfxLabel = "COIN PICKUP";
        uint16_t freqs[] = {2637, 3951, 0};
        uint16_t durs[]  = {85, 210, 450};
        setBuzzerFreq(freqs[sfxSubStep]);
        sfxStepAtMs = nowMs + durs[sfxSubStep];
        sfxSubStep++;
        if (sfxSubStep >= 3) { sfxSubStep = 0; sfxPhase = 3; }
      } else {
        // Laser zap
        sfxLabel = "LASER ZAP";
        if (sfxSubStep < 9) {
          setBuzzerFreq(4200 - sfxSubStep * 320);
          sfxStepAtMs = nowMs + 26;
          sfxSubStep++;
        } else {
          setBuzzerFreq(0);
          sfxStepAtMs = nowMs + 500;
          sfxSubStep = 0;
          sfxPhase = 0;
        }
      }
    }
  }
}

void renderOLED(unsigned long nowMs) {
  display.clearBuffer();
  display.setDrawColor(1);

  // Header
  display.setFont(u8g2_font_5x7_tf);
  display.setCursor(2, 8);
  display.print(modeName(currentMode));
  display.setCursor(98, 8);
  display.print(F("D25"));
  display.drawHLine(0, 10, 128);

  // Big frequency readout
  display.setFont(u8g2_font_logisoso18_tn);
  display.setCursor(4, 36);
  display.print(activeFreq);

  display.setFont(u8g2_font_6x10_tf);
  display.print(F(" Hz"));

  // Sound level / wave visualizer on right side
  if (activeFreq > 0) {
    for (int i = 0; i < 4; i++) {
      int h = 6 + ((nowMs / 45 + i * 3) % 14);
      display.drawBox(98 + i * 6, 36 - h, 4, h);
    }
  } else {
    display.setFont(u8g2_font_5x7_tf);
    display.setCursor(94, 32);
    display.print(F("SILENT"));
  }

  // Middle info bar
  display.setFont(u8g2_font_5x7_tf);
  display.setCursor(4, 49);
  if (currentMode == TestMode::FreqSweep) {
    display.drawFrame(4, 41, 120, 7);
    int barW = ((sweepFreq - 500) * 116) / 4500;
    display.drawBox(6, 43, constrain(barW, 0, 116), 3);
  } else if (currentMode == TestMode::TouchBeep) {
    display.print(F("NEXT NOTE: "));
    display.print(SCALE_NAMES[scaleIdx]);
    display.print(F(" ("));
    display.print(SCALE_NOTES[scaleIdx]);
    display.print(F(" Hz)"));
  } else if (currentMode == TestMode::SfxShowcase) {
    display.print(F("EFFECT: "));
    display.print(sfxLabel);
  } else if (currentMode == TestMode::Melody) {
    display.print(F("PLAYING CHIPTUNE..."));
  } else {
    display.print(F("BUZZER OFF (D25=0Hz)"));
  }

  // Footer controls
  display.drawHLine(0, 53, 128);
  display.setCursor(2, 62);
  if (currentMode == TestMode::TouchBeep) {
    display.print(F("TAP:BEEP   HOLD:NEXT"));
  } else {
    display.print(F("TAP:NEXT   HOLD:MUTE"));
  }

  display.sendBuffer();
}

}  // namespace

void setup() {
  Serial.begin(115200);
  delay(350);

  pinMode(TOUCH_DO_PIN, INPUT);
  ledcAttach(BUZZER_PIN, 2000, 10);
  ledcWriteTone(BUZZER_PIN, 0);

  Wire.begin(OLED_SDA_PIN, OLED_SCL_PIN);
  display.setI2CAddress(OLED_I2C_ADDR << 1);
  display.setBusClock(400000);
  display.begin();

  // Quick boot confirmation chime (C7 -> E7 -> G7)
  ledcWriteTone(BUZZER_PIN, 2093); delay(90);
  ledcWriteTone(BUZZER_PIN, 2637); delay(90);
  ledcWriteTone(BUZZER_PIN, 3136); delay(120);
  ledcWriteTone(BUZZER_PIN, 0);

  Serial.println();
  Serial.println(F("================================================"));
  Serial.println(F(" ESP32 Piezo Ceramic Buzzer Test (GPIO 25 + GND)"));
  Serial.println(F("================================================"));
  Serial.println(F("[INIT] Buzzer: GPIO 25 (LEDC PWM) + GND"));
  Serial.println(F("[INIT] OLED: SH1106 128x64 @ 0x3C | Touch: GPIO 27"));
  Serial.println(F("[INIT] Touch: Tap=Next (or Beep in Mode 3), Hold=Mute/Next"));
  Serial.println(F("[INIT] Serial: '1'-'5' mode, 'm'=mute, 'f <Hz>' fixed tone"));

  enterMode(TestMode::FreqSweep, millis());
}

void loop() {
  unsigned long nowMs = millis();
  pollTouch(nowMs);
  pollSerial(nowMs);
  updateBuzzerAudio(nowMs);

  if ((nowMs - lastFrameMs) >= FRAME_INTERVAL_MS) {
    lastFrameMs = nowMs;
    renderOLED(nowMs);
  }
}
