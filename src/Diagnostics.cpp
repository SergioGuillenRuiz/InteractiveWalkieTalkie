#include <Arduino.h>
#include "Config.h"
#include "Diagnostics.h"
#include "Display.h"
#include "Inputs.h"
#include "MyLora.h"
#include "Clock.h"
#include "Pairing.h"
#include "Identity.h"
#include "Battery.h"
#include "States.h"

// --- Medidas de fondo (las alimenta Diag_tick) ---
static bool          s_frozen = false;       // mientras la pantalla de diagnostico esta abierta no se mide (mediria su propio bucle)
static unsigned long s_last = 0;
static float         s_avg = 0;              // media movil del tiempo de vuelta (ms)
static unsigned long s_winStart = 0, s_winMax = 0, s_shownMax = 0;   // maximo de la ultima ventana de 10 s ya completa
static uint32_t      s_minHeap = 0xFFFFFFFFu;

static uint32_t freeHeap() {
#if defined(ESP8266)
  return ESP.getFreeHeap();
#else
  return 0;
#endif
}

void Diag_tick() {
  if (s_frozen) return;
  unsigned long now = millis();
  if (s_last) {
    unsigned long dt = now - s_last;
    s_avg += ((float)dt - s_avg) * 0.1f;
    if (dt > s_winMax) s_winMax = dt;
  }
  s_last = now;
  if (now - s_winStart >= 10000UL) { s_shownMax = s_winMax; s_winMax = 0; s_winStart = now; }
  uint32_t h = freeHeap();
  if (h && h < s_minHeap) s_minHeap = h;
}

// --- Pantalla ---
static void chip(int x, int y, const char *label, bool on) {
  if (on) { display.fillRoundRect(x, y - 1, 12, 10, 2, SH110X_WHITE); display.setTextColor(SH110X_BLACK); }
  else    { display.drawRoundRect(x, y - 1, 12, 10, 2, SH110X_WHITE); display.setTextColor(SH110X_WHITE); }
  display.setCursor(x + 3, y); display.print(label);
  display.setTextColor(SH110X_WHITE);
}

static void row(int i, const String &s) {
  display.setCursor(4, 16 + i * 10);
  display.print(s);
}

static String upStr() {
  unsigned long s = millis() / 1000UL;
  char b[12];
  if (s >= 3600UL) snprintf(b, sizeof b, "%luh%02lum", s / 3600UL, (s / 60UL) % 60UL);
  else             snprintf(b, sizeof b, "%lum%02lus", s / 60UL, s % 60UL);
  return String(b);
}

static void drawDiag(int potMin, int potMax) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  drawTitleBar("Diagnostico", PROJECT_VERSION);

  uint8_t ver = Lora_chipVersion();
  char b[28];
  if (loraReady && ver == 0x12) snprintf(b, sizeof b, "LoRa SX1276 v12 OK");
  else                          snprintf(b, sizeof b, "LoRa ERROR reg=0x%02X", ver);
  row(0, b);

  const char *mode = !loraReady ? "OFF" : Lora_isAsleep() ? "SLEEP" : Lora_rangeMode() ? "SF10" : Lora_busy() ? "BUSY" : "RX";
  snprintf(b, sizeof b, "Radio %s  RSSI %d", mode, loraReady ? Lora_rssi() : 0);
  row(1, b);

#if defined(ESP8266)
  snprintf(b, sizeof b, "Heap %lu.%luk min %lu.%luk", (unsigned long)(freeHeap() / 1000), (unsigned long)((freeHeap() / 100) % 10),
           (unsigned long)(s_minHeap / 1000), (unsigned long)((s_minHeap / 100) % 10));
#else
  snprintf(b, sizeof b, "Heap (solo en placa)");
#endif
  row(2, b);

  snprintf(b, sizeof b, "Bucle %dms max %lums", (int)(s_avg + 0.5f), s_shownMax > s_winMax ? s_shownMax : s_winMax);
  row(3, b);

  int raw = analogRead(A0);
  snprintf(b, sizeof b, "Pote %d %d..%d", raw, potMin, potMax);
  row(4, b);

  display.setCursor(4, 16 + 5 * 10); display.print("Botones");
  chip(60, 16 + 5 * 10, "A", isMorsePressed());
  chip(80, 16 + 5 * 10, "B", isFinishPressed());

  snprintf(b, sizeof b, "Hora %s  Pareja %s", Clock_isSynced() ? "ok" : "--", Pairing_isPaired() ? "si" : "no");
  row(6, b);

  snprintf(b, sizeof b, "ID %u  Up %s", (unsigned)Device_id(), upStr().c_str());
  row(7, b);

  if (Battery_available()) snprintf(b, sizeof b, "Bateria %u%%", (unsigned)Battery_percent());
  else                     snprintf(b, sizeof b, "Bateria sin medida");
  row(8, b);

  Ui_hintBar("B", "Manten: salir");
  display.display();
}

void startDiagnostics() {
  while (isFinishPressed() || isMorsePressed()) { backgroundTick(false); delay(10); }   // soltar la tecla de "abrir"
  s_frozen = true;
  int potMin = 1023, potMax = 0;
  unsigned long lastDraw = 0, bStart = 0, lastInput = millis();
  bool bWas = false;

  while (true) {
    backgroundTick(false);
    unsigned long now = millis();
    int raw = analogRead(A0);
    if (raw < potMin) potMin = raw;
    if (raw > potMax) potMax = raw;
    bool a = isMorsePressed(), b = isFinishPressed();
    if (a || b) lastInput = now;
    if (b && !bWas) bStart = now;
    bWas = b;
    if (b && now - bStart >= 1000) break;                 // B larga: salir
    if (now - lastInput > 300000UL) break;                // 5 minutos sin tocar nada: salir
    if (now - lastDraw >= 150) { drawDiag(potMin, potMax); lastDraw = now; }
    delay(10);
  }

  s_frozen = false;
  s_last = 0;
  while (isFinishPressed() || isMorsePressed()) { backgroundTick(false); delay(10); }
  mainState = STATE_IDLE;
  lastInteraction = millis();
  Display_clear();
}

// --- Aviso de arranque ---
static void drawLoraBoot(uint8_t ver) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  drawTitleBar("LoRa no responde");
  char b[28];
  snprintf(b, sizeof b, "Registro leido: 0x%02X", ver);
  Ui_center(b, 18);
  Ui_center("(debe ser 0x12)", 28);
  Ui_center("Revisa:", 44);
  Ui_center("antena y 3V3 / GND", 54);
  Ui_center("NSS D8   RST D0", 64);
  Ui_center("DIO0 D1   SCK D5", 74);
  Ui_center("MISO D6   MOSI D7", 84);
  if (ver == 0x00 || ver == 0xFF) Ui_center("00/FF: sin respuesta", 98);
  Ui_hintBar("A", "Seguir", "B", "Repetir");
  display.display();
}

void Diag_loraBootCheck() {
  while (!loraReady) {
    drawLoraBoot(Lora_chipVersion());
    while (isMorsePressed() || isFinishPressed()) delay(10);
    while (true) {
      if (isMorsePressed()) { while (isMorsePressed()) delay(10); Display_clear(); return; }   // seguir sin radio
      if (isFinishPressed()) { while (isFinishPressed()) delay(10); break; }
      delay(15);
    }
    Lora_begin();                                            // reintentar
  }
  Display_clear();
}
