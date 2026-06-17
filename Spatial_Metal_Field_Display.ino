#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include "driver/pcnt.h"

// =====================================================
// SPATIAL METAL FIELD DISPLAY MINI
// ESP32 + LM339 + BC547 LC Oscillator + OLED
// With Serial Plotter Data Analysis Output
// =====================================================

// ---------------- PIN CONFIG ----------------
#define FREQ_PIN      27
#define CAL_BUTTON    14
#define OLED_SDA      21
#define OLED_SCL      22

// ---------------- OLED CONFIG ----------------
#define SCREEN_WIDTH  128
#define SCREEN_HEIGHT 64
#define OLED_ADDR     0x3C

Adafruit_SSD1306 display(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire, -1);

// ---------------- PCNT CONFIG ----------------
static const pcnt_unit_t PCNT_UNIT_USED = PCNT_UNIT_0;
static const pcnt_channel_t PCNT_CHANNEL_USED = PCNT_CHANNEL_0;

// Penting:
// Dengan f0 sekitar 157 kHz, SAMPLE_MS jangan terlalu besar.
// 100 ms = count sekitar 15700, masih aman di bawah limit 32767.
const uint16_t SAMPLE_MS = 100;

// Minimum sinyal valid
const float MIN_VALID_HZ = 1000.0;

// Smoothing.
// Makin kecil = makin stabil tapi respons lebih lambat.
// 0.08 sampai 0.15 cocok untuk alat breadboard.
const float ALPHA = 0.10;

// Threshold analisis.
// Karena alat kamu cukup sensitif, kita buat threshold lebih realistis.
const float THRESH_WEAK_HZ   = 1000.0;   // 1 kHza
const float THRESH_MED_HZ    = 1500.0;   // 4 kHz
const float THRESH_STRONG_HZ = 4000.0;  // 10 kHz

const float BAR_FULL_HZ = 6000.0;

// Serial Plotter interval
const uint16_t PLOT_INTERVAL_MS = 200;

// ---------------- GLOBAL VARIABLE ----------------
float fRaw = 0;
float fSmooth = 0;
float f0 = 0;
float df = 0;

bool smoothReady = false;
bool baselineSet = false;

unsigned long lastDisplayMs = 0;
unsigned long lastPlotMs = 0;
unsigned long lastCalMs = 0;

String calMessage = "";

// =====================================================
// SETUP PCNT HARDWARE COUNTER
// =====================================================
void setupPCNT() {
  pcnt_config_t pcnt_config = {};

  pcnt_config.pulse_gpio_num = FREQ_PIN;
  pcnt_config.ctrl_gpio_num = PCNT_PIN_NOT_USED;
  pcnt_config.channel = PCNT_CHANNEL_USED;
  pcnt_config.unit = PCNT_UNIT_USED;

  pcnt_config.pos_mode = PCNT_COUNT_INC;
  pcnt_config.neg_mode = PCNT_COUNT_DIS;

  pcnt_config.lctrl_mode = PCNT_MODE_KEEP;
  pcnt_config.hctrl_mode = PCNT_MODE_KEEP;

  pcnt_config.counter_h_lim = 32767;
  pcnt_config.counter_l_lim = 0;

  pcnt_unit_config(&pcnt_config);

  // Untuk sinyal 100 kHz ke atas, filter dimatikan.
  pcnt_filter_disable(PCNT_UNIT_USED);

  pcnt_counter_pause(PCNT_UNIT_USED);
  pcnt_counter_clear(PCNT_UNIT_USED);
  pcnt_counter_resume(PCNT_UNIT_USED);
}

// =====================================================
// READ FREQUENCY
// =====================================================
float readFrequencyHz() {
  int16_t count = 0;

  pcnt_counter_pause(PCNT_UNIT_USED);
  pcnt_counter_clear(PCNT_UNIT_USED);
  pcnt_counter_resume(PCNT_UNIT_USED);

  delay(SAMPLE_MS);

  pcnt_counter_pause(PCNT_UNIT_USED);
  pcnt_get_counter_value(PCNT_UNIT_USED, &count);
  pcnt_counter_clear(PCNT_UNIT_USED);
  pcnt_counter_resume(PCNT_UNIT_USED);

  if (count < 0) count = 0;

  float freqHz = (float)count * (1000.0 / SAMPLE_MS);
  return freqHz;
}

// =====================================================
// AVERAGE FREQUENCY FOR CALIBRATION
// =====================================================
float averageFrequencyHz(uint8_t samples) {
  float sum = 0;
  uint8_t validCount = 0;

  for (uint8_t i = 0; i < samples; i++) {
    float f = readFrequencyHz();

    if (f >= MIN_VALID_HZ) {
      sum += f;
      validCount++;
    }

    delay(20);
  }

  if (validCount == 0) return 0;
  return sum / validCount;
}

// =====================================================
// FORMAT FREQUENCY
// =====================================================
String formatFreq(float hz) {
  if (hz >= 1000.0) {
    return String(hz / 1000.0, 3) + " kHz";
  } else {
    return String(hz, 0) + " Hz";
  }
}

// =====================================================
// RESPONSE STATUS
// =====================================================
String getResponseStatus(float deltaHz) {
  if (!baselineSet) return "NO BASELINE";
  if (deltaHz < THRESH_WEAK_HZ) return "QUIET";
  if (deltaHz < THRESH_MED_HZ) return "WEAK";
  if (deltaHz < THRESH_STRONG_HZ) return "MEDIUM";
  return "STRONG";
}

// =====================================================
// BUTTON DEBOUNCE
// =====================================================
bool calButtonPressed() {
  static int lastReading = HIGH;
  static int stableState = HIGH;
  static unsigned long lastDebounceTime = 0;

  int reading = digitalRead(CAL_BUTTON);

  if (reading != lastReading) {
    lastDebounceTime = millis();
    lastReading = reading;
  }

  if ((millis() - lastDebounceTime) > 50) {
    if (reading != stableState) {
      stableState = reading;

      if (stableState == LOW) {
        return true;
      }
    }
  }

  return false;
}

// =====================================================
// OLED CAL SCREEN
// =====================================================
void showCalibratingScreen() {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Spatial Metal Field");

  display.setTextSize(2);
  display.setCursor(0, 22);
  display.println("CAL...");

  display.setTextSize(1);
  display.setCursor(0, 50);
  display.println("Keep object still");

  display.display();
}

// =====================================================
// OLED MAIN DISPLAY
// =====================================================
void updateDisplay(bool signalValid) {
  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);

  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Spatial Metal Field");
  display.drawLine(0, 10, 127, 10, SSD1306_WHITE);

  if (!signalValid) {
    display.setTextSize(2);
    display.setCursor(0, 18);
    display.println("NO");
    display.println("SIGNAL");

    display.setTextSize(1);
    display.setCursor(0, 52);
    display.println("Check oscillator");
    display.display();
    return;
  }

  display.setTextSize(1);

  display.setCursor(0, 14);
  display.print("fNow: ");
  display.println(formatFreq(fSmooth));

  display.setCursor(0, 24);
  display.print("f0  : ");
  if (baselineSet) display.println(formatFreq(f0));
  else display.println("Press CAL");

  display.setCursor(0, 34);
  display.print("df  : ");
  if (baselineSet) display.println(formatFreq(df));
  else display.println("-");

  display.setCursor(0, 44);
  display.print("RESP: ");
  display.println(getResponseStatus(df));

  display.drawRect(0, 55, 128, 8, SSD1306_WHITE);

  if (baselineSet) {
    int fillW = (int)((df / BAR_FULL_HZ) * 126.0);
    fillW = constrain(fillW, 0, 126);
    display.fillRect(1, 56, fillW, 6, SSD1306_WHITE);
  }

  if (millis() - lastCalMs < 1200 && calMessage.length() > 0) {
    display.fillRect(75, 42, 53, 10, SSD1306_BLACK);
    display.setCursor(78, 44);
    display.print(calMessage);
  }

  display.display();
}

// =====================================================
// SERIAL PLOTTER OUTPUT
// =====================================================
void printPlotter(bool signalValid) {
  float rawShiftHz = 0;
  float smoothShiftHz = 0;
  float dfHz = 0;

  if (signalValid && baselineSet) {
    rawShiftHz = fRaw - f0;
    smoothShiftHz = fSmooth - f0;
    dfHz = abs(fSmooth - f0);
  }

  // Satuan kHz agar grafik tidak terlalu besar angkanya.
  Serial.print("RawShift_kHz:");
  Serial.print(rawShiftHz / 1000.0, 3);

  Serial.print("\tSmoothShift_kHz:");
  Serial.print(smoothShiftHz / 1000.0, 3);

  Serial.print("\tDF_kHz:");
  Serial.print(dfHz / 1000.0, 3);

  Serial.print("\tZero:");
  Serial.print(0.0, 3);

  Serial.print("\tWeak_kHz:");
  Serial.print(THRESH_WEAK_HZ / 1000.0, 3);

  Serial.print("\tMedium_kHz:");
  Serial.print(THRESH_MED_HZ / 1000.0, 3);

  Serial.print("\tStrong_kHz:");
  Serial.print(THRESH_STRONG_HZ / 1000.0, 3);

  Serial.println();
}

// =====================================================
// SETUP
// =====================================================
void setup() {
  Serial.begin(115200);
  delay(500);

  pinMode(CAL_BUTTON, INPUT_PULLUP);
  pinMode(FREQ_PIN, INPUT);

  Wire.begin(OLED_SDA, OLED_SCL);

  if (!display.begin(SSD1306_SWITCHCAPVCC, OLED_ADDR)) {
    while (true) {
      delay(1000);
    }
  }

  display.clearDisplay();
  display.setTextColor(SSD1306_WHITE);
  display.setTextSize(1);
  display.setCursor(0, 0);
  display.println("Spatial Metal Field");
  display.println("Serial Plotter Mode");
  display.println("");
  display.println("GPIO27: Frequency");
  display.println("GPIO14: CAL");
  display.println("");
  display.println("Press CAL to zero");
  display.display();

  setupPCNT();

  delay(1000);
}

// =====================================================
// LOOP
// =====================================================
void loop() {
  fRaw = readFrequencyHz();

  bool signalValid = (fRaw >= MIN_VALID_HZ);

  if (signalValid) {
    if (!smoothReady) {
      fSmooth = fRaw;
      smoothReady = true;
    } else {
      fSmooth = (ALPHA * fRaw) + ((1.0 - ALPHA) * fSmooth);
    }
  }

  if (calButtonPressed()) {
    showCalibratingScreen();

    float avg = averageFrequencyHz(10);

    if (avg >= MIN_VALID_HZ) {
      f0 = avg;
      fSmooth = avg;
      baselineSet = true;
      calMessage = "CAL OK";
    } else {
      calMessage = "NO SIG";
    }

    lastCalMs = millis();
  }

  if (signalValid && baselineSet) {
    df = abs(fSmooth - f0);
  } else {
    df = 0;
  }

  if (millis() - lastDisplayMs > 200) {
    updateDisplay(signalValid);
    lastDisplayMs = millis();
  }

  if (millis() - lastPlotMs > PLOT_INTERVAL_MS) {
    printPlotter(signalValid);
    lastPlotMs = millis();
  }
}