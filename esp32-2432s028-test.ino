// Kod powstal przy pomocy AI (Muse); testy na sprzecie i decyzje
// projektowe: FlyLokietek.
//
// Test plytki ESP32-2432S028 (Cheap Yellow Display, CYD).
// Sprawdza: wyswietlacz 240x320, dotyk XPT2046, diode RGB, czujnik
// swiatla (LDR), karte microSD, przycisk BOOT i wyjscie glosnika.
//
// UWAGA - dwa warianty plytki pod ta sama nazwa:
//   1x micro-USB          -> sterownik ILI9341
//   micro-USB + USB-C     -> sterownik ST7789
// Sterownik wybiera sie przy kompilacji (flagi TFT_eSPI, patrz README.md).
// Gotowe pliki .bin dla obu wariantow mozna wgrac web flasherem
// jako merged binary pod adres 0x0.
//
// Piny (zgodne z wariantem jczn_2432s028r w Arduino-ESP32):
//   TFT (HSPI):  MOSI 13, MISO 12, SCLK 14, CS 15, DC 2, BL 21, RST = EN
//   Dotyk:       CLK 25, MOSI 32, MISO 39, CS 33, IRQ 36
//   microSD:     SCK 18, MISO 19, MOSI 23, CS 5
//   LED RGB:     R 4, G 16, B 17 (aktywna w stanie LOW)
//   LDR: 34, glosnik: 26, przycisk BOOT: 0

#include <TFT_eSPI.h>
#include <SPI.h>
#include <SD.h>

TFT_eSPI tft = TFT_eSPI();

// --- Piny ---
constexpr uint8_t PIN_BOOT = 0;
constexpr uint8_t PIN_LED_R = 4;
constexpr uint8_t PIN_LED_G = 16;
constexpr uint8_t PIN_LED_B = 17;
constexpr uint8_t PIN_SPEAKER = 26;
constexpr uint8_t PIN_LDR = 34;

constexpr uint8_t PIN_TOUCH_CLK = 25;
constexpr uint8_t PIN_TOUCH_MOSI = 32;
constexpr uint8_t PIN_TOUCH_MISO = 39;
constexpr uint8_t PIN_TOUCH_CS = 33;
constexpr uint8_t PIN_TOUCH_IRQ = 36;

constexpr uint8_t PIN_SD_SCK = 18;
constexpr uint8_t PIN_SD_MISO = 19;
constexpr uint8_t PIN_SD_MOSI = 23;
constexpr uint8_t PIN_SD_CS = 5;

#if defined(ST7789_DRIVER)
constexpr const char *DRIVER_NAME = "ST7789 (2x USB)";
#elif defined(ILI9341_2_DRIVER) || defined(ILI9341_DRIVER)
constexpr const char *DRIVER_NAME = "ILI9341 (1x USB)";
#else
constexpr const char *DRIVER_NAME = "nieznany sterownik";
#endif

SPIClass touchSPI(VSPI);

struct TouchPoint {
  uint16_t x;  // surowy odczyt 0..4095
  uint16_t y;
  uint16_t z;  // nacisk
};

// Obszar rysowania dotykiem (dolna czesc ekranu 320x240).
constexpr int16_t CANVAS_X = 6;
constexpr int16_t CANVAS_Y = 130;
constexpr int16_t CANVAS_W = 308;
constexpr int16_t CANVAS_H = 102;

char sdStatus[40] = "SD: nie sprawdzono";
uint32_t bootPressCount = 0;
bool bootStablePressed = false;
bool bootLastReading = false;
uint32_t bootLastChangeMs = 0;

int ledStep = -1;
uint32_t lastLedChangeMs = 0;
uint32_t lastLdrUpdateMs = 0;
uint32_t lastUptimeSecond = UINT32_MAX;
uint32_t lastTouchDrawMs = 0;
bool touchWasActive = false;

// --- Dioda RGB (LOW = swieci) ---
void setLed(bool r, bool g, bool b) {
  digitalWrite(PIN_LED_R, r ? LOW : HIGH);
  digitalWrite(PIN_LED_G, g ? LOW : HIGH);
  digitalWrite(PIN_LED_B, b ? LOW : HIGH);
}

struct LedState {
  const char *label;
  bool r, g, b;
  uint16_t boxColor;
};

const LedState LED_STATES[] = {
  {"CZERWONA", true,  false, false, TFT_RED},
  {"ZIELONA",  false, true,  false, TFT_GREEN},
  {"NIEBIESKA", false, false, true,  TFT_BLUE},
  {"BIALA",    true,  true,  true,  TFT_WHITE},
  {"ZGASZONA", false, false, false, TFT_BLACK},
};
constexpr int LED_STATE_COUNT = sizeof(LED_STATES) / sizeof(LED_STATES[0]);

// --- Dotyk XPT2046 (surowy odczyt SPI, bez dodatkowej biblioteki) ---
uint16_t readTouchChannel(uint8_t command) {
  touchSPI.beginTransaction(SPISettings(1000000, MSBFIRST, SPI_MODE0));
  digitalWrite(PIN_TOUCH_CS, LOW);
  touchSPI.transfer(command);
  const uint16_t raw = touchSPI.transfer16(0) >> 3;
  digitalWrite(PIN_TOUCH_CS, HIGH);
  touchSPI.endTransaction();
  return raw & 0x0FFF;
}

bool readTouch(TouchPoint &point) {
  if (digitalRead(PIN_TOUCH_IRQ) != LOW) {
    return false;
  }
  // Pierwszy odczyt po dotknieciu bywa niestabilny - odrzucamy go.
  readTouchChannel(0xD0);
  point.x = readTouchChannel(0xD0);  // pozycja X
  point.y = readTouchChannel(0x90);  // pozycja Y
  const uint16_t z1 = readTouchChannel(0xB0);
  const uint16_t z2 = readTouchChannel(0xC0);
  point.z = z1 + 4095 - z2;
  return point.x > 100 && point.x < 4000 && point.y > 100 && point.y < 4000;
}

// --- Rysowanie ekranu ---
void drawHeader() {
  tft.fillRect(0, 0, 320, 38, TFT_NAVY);
  tft.setTextDatum(TC_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_NAVY);
  tft.drawString("ESP32-2432S028 TEST", 160, 2, 4);
  tft.setTextColor(TFT_CYAN, TFT_NAVY);
  char subtitle[48];
  snprintf(subtitle, sizeof(subtitle), "CYD 240x320 + dotyk XPT2046 | %s",
           DRIVER_NAME);
  tft.drawString(subtitle, 160, 28, 1);
}

void drawTouchLine(const char *text) {
  tft.fillRect(0, 42, 320, 18, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_YELLOW, TFT_BLACK);
  tft.drawString(text, 8, 44, 2);
}

void drawBootLdrLine() {
  tft.fillRect(0, 62, 320, 18, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  char line[64];
  snprintf(line, sizeof(line), "BOOT: %lu    LDR (swiatlo): %d",
           static_cast<unsigned long>(bootPressCount),
           analogRead(PIN_LDR));
  tft.drawString(line, 8, 64, 2);
}

void drawSdLedLine() {
  tft.fillRect(0, 82, 320, 18, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_WHITE, TFT_BLACK);
  tft.drawString(sdStatus, 8, 84, 2);

  if (ledStep >= 0) {
    const LedState &state = LED_STATES[ledStep];
    char line[32];
    snprintf(line, sizeof(line), "LED: %s", state.label);
    tft.setTextDatum(TR_DATUM);
    tft.drawString(line, 292, 84, 2);
    tft.fillRect(298, 84, 14, 14, state.boxColor);
    tft.drawRect(298, 84, 14, 14, TFT_DARKGREY);
  }
}

void drawUptimeLine(uint32_t uptimeSeconds) {
  tft.fillRect(0, 102, 320, 18, TFT_BLACK);
  tft.setTextDatum(TL_DATUM);
  tft.setTextColor(TFT_CYAN, TFT_BLACK);
  char line[72];
  snprintf(line, sizeof(line),
           "Czas: %lu s   Rysuj palcem w ramce, BOOT = czysc",
           static_cast<unsigned long>(uptimeSeconds));
  tft.drawString(line, 8, 104, 2);
}

void clearCanvas() {
  tft.fillRect(CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H, TFT_BLACK);
  tft.drawRect(CANVAS_X, CANVAS_Y, CANVAS_W, CANVAS_H, TFT_DARKGREY);
  tft.setTextDatum(MC_DATUM);
  tft.setTextColor(TFT_DARKGREY, TFT_BLACK);
  tft.drawString("TU RYSUJ DOTYKIEM", CANVAS_X + CANVAS_W / 2,
                 CANVAS_Y + CANVAS_H / 2, 2);
}

void drawMainScreen() {
  tft.fillScreen(TFT_BLACK);
  drawHeader();
  drawTouchLine("Dotyk: brak (dotknij ekranu)");
  drawBootLdrLine();
  drawSdLedLine();
  drawUptimeLine(millis() / 1000);
  clearCanvas();
}

void showColorTest() {
  // Cztery pionowe pasy: czerwony, zielony, niebieski i bialy.
  tft.fillRect(0,   0, 80, 240, TFT_RED);
  tft.fillRect(80,  0, 80, 240, TFT_GREEN);
  tft.fillRect(160, 0, 80, 240, TFT_BLUE);
  tft.fillRect(240, 0, 80, 240, TFT_WHITE);
  delay(900);
}

// Test karty microSD - robiony przed uruchomieniem dotyku, bo SD i dotyk
// korzystaja z tej samej magistrali VSPI (na innych pinach).
void testSdCard() {
  SPIClass sdSPI(VSPI);
  sdSPI.begin(PIN_SD_SCK, PIN_SD_MISO, PIN_SD_MOSI, PIN_SD_CS);
  if (SD.begin(PIN_SD_CS, sdSPI)) {
    const uint64_t sizeMb = SD.cardSize() / (1024ULL * 1024ULL);
    snprintf(sdStatus, sizeof(sdStatus), "SD: OK %llu MB",
             static_cast<unsigned long long>(sizeMb));
    SD.end();
  } else {
    snprintf(sdStatus, sizeof(sdStatus), "SD: brak karty");
  }
  sdSPI.end();
  Serial.println(sdStatus);
}

void updateLed(uint32_t nowMs) {
  if (ledStep >= 0 && nowMs - lastLedChangeMs < 800) {
    return;
  }
  lastLedChangeMs = nowMs;
  ledStep = (ledStep + 1) % LED_STATE_COUNT;
  const LedState &state = LED_STATES[ledStep];
  setLed(state.r, state.g, state.b);
  drawSdLedLine();
}

void updateBootButton(uint32_t nowMs) {
  const bool readingPressed = digitalRead(PIN_BOOT) == LOW;

  if (readingPressed != bootLastReading) {
    bootLastReading = readingPressed;
    bootLastChangeMs = nowMs;
  }

  if (readingPressed != bootStablePressed &&
      nowMs - bootLastChangeMs >= 35) {
    bootStablePressed = readingPressed;
    if (bootStablePressed) {
      ++bootPressCount;
      Serial.printf("BOOT wcisniety, liczba wcisniec=%lu\n",
                    static_cast<unsigned long>(bootPressCount));
      tone(PIN_SPEAKER, 880, 80);  // krotki sygnal, jesli glosnik podlaczony
      drawBootLdrLine();
      clearCanvas();
    }
  }
}

void updateTouch(uint32_t nowMs) {
  TouchPoint point;
  if (!readTouch(point)) {
    if (touchWasActive) {
      touchWasActive = false;
      drawTouchLine("Dotyk: brak (dotknij ekranu)");
    }
    return;
  }

  // Mapowanie surowych odczytow na ekran 320x240 (orientacja pozioma).
  // Wartosci graniczne sa przyblizone - glownym dowodem dzialania dotyku
  // sa zmieniajace sie surowe X/Y/Z, kropka ma tylko mniej wiecej
  // podazac za palcem.
  const int16_t screenX =
      constrain(map(point.x, 240, 3800, 0, 319), 0, 319);
  const int16_t screenY =
      constrain(map(point.y, 240, 3800, 0, 239), 0, 239);

  if (screenX > CANVAS_X && screenX < CANVAS_X + CANVAS_W &&
      screenY > CANVAS_Y && screenY < CANVAS_Y + CANVAS_H) {
    tft.fillCircle(screenX, screenY, 4, TFT_YELLOW);
  }

  if (!touchWasActive || nowMs - lastTouchDrawMs >= 100) {
    lastTouchDrawMs = nowMs;
    touchWasActive = true;
    char line[64];
    snprintf(line, sizeof(line), "Dotyk X: %u  Y: %u  Z: %u",
             point.x, point.y, point.z);
    drawTouchLine(line);
    Serial.println(line);
  }
}

void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.printf("ESP32-2432S028 (CYD): start testu, sterownik %s\n",
                DRIVER_NAME);

  pinMode(PIN_BOOT, INPUT_PULLUP);
  pinMode(PIN_LDR, INPUT);
  pinMode(PIN_LED_R, OUTPUT);
  pinMode(PIN_LED_G, OUTPUT);
  pinMode(PIN_LED_B, OUTPUT);
  setLed(false, false, false);

  // Test diody RGB jeszcze przed ekranem: R -> G -> B.
  setLed(true, false, false);
  delay(250);
  setLed(false, true, false);
  delay(250);
  setLed(false, false, true);
  delay(250);
  setLed(false, false, false);

  tft.init();
  tft.setRotation(1);  // 320x240, orientacja pozioma
  showColorTest();

  testSdCard();

  pinMode(PIN_TOUCH_CS, OUTPUT);
  digitalWrite(PIN_TOUCH_CS, HIGH);
  pinMode(PIN_TOUCH_IRQ, INPUT);
  touchSPI.begin(PIN_TOUCH_CLK, PIN_TOUCH_MISO, PIN_TOUCH_MOSI,
                 PIN_TOUCH_CS);

  drawMainScreen();
  tone(PIN_SPEAKER, 880, 80);

  Serial.println("Ekran gotowy. Dotykaj ekranu i naciskaj BOOT.");
}

void loop() {
  const uint32_t nowMs = millis();

  updateTouch(nowMs);
  updateBootButton(nowMs);
  updateLed(nowMs);

  if (nowMs - lastLdrUpdateMs >= 500) {
    lastLdrUpdateMs = nowMs;
    drawBootLdrLine();
  }

  const uint32_t uptimeSeconds = nowMs / 1000;
  if (uptimeSeconds != lastUptimeSecond) {
    lastUptimeSecond = uptimeSeconds;
    drawUptimeLine(uptimeSeconds);
  }

  delay(5);
}
