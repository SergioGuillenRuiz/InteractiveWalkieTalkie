#include <Arduino.h>
#include "Config.h"
#include "Battery.h"

// Lectura cruda del ADC de la batería (0..1023).
static int batteryReadRaw() {
#if defined(ESP8266)
  // HARDWARE REAL: el único ADC (A0) lo usa el potenciómetro. Para medir la batería hay que cablear una fuente
  // dedicada (divisor en un ADC propio / multiplexor, o ESP.getVcc() sacrificando el pote). Entonces: devolver aquí la
  // lectura (suavizada con una media móvil / EMA para que el medidor no parpadee) y poner BATTERY_SENSE_HW a 1.
  return 1023;   // <-- AJUSTAR AL HARDWARE (solo se usa con BATTERY_SENSE_HW = 1)
#else
  return analogRead(PIN_VBAT);   // simulador: canal de batería mockeado
#endif
}

bool Battery_available() {
#if defined(ESP8266)
  return BATTERY_SENSE_HW != 0;
#else
  return true;
#endif
}

uint8_t Battery_percent() {
  if (!Battery_available()) return 0xFF;
  int raw = batteryReadRaw();
#if defined(ESP8266)
  // Mapeo del ADC real a % (AJUSTAR a tu divisor: raw vacío..lleno).
  long pct = map(raw, 0, 1023, 0, 100);
#else
  long pct = (long)raw * 100 / 1023;   // simulador: lineal y predecible
#endif
  if (pct < 0)   pct = 0;
  if (pct > 100) pct = 100;
  return (uint8_t)pct;
}

bool Battery_isLow() {
  static bool low = false;             // histéresis para no parpadear
  if (!Battery_available()) return false;
  uint8_t pct = Battery_percent();
  if (low) { if (pct >= BATT_OK_PCT)  low = false; }
  else     { if (pct <= BATT_LOW_PCT) low = true;  }
  return low;
}
