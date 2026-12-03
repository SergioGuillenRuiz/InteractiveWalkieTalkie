#ifndef BATTERY_H
#define BATTERY_H

#include <Arduino.h>

// ============================================================
//  Estado de la batería (LiPo 3.2V).
//
//  AVISO DE HARDWARE: el ESP8266 tiene UN solo ADC y A0 ya lo usa el
//  potenciómetro. Medir la batería en la placa real requiere hardware dedicado
//  (divisor en otro ADC / multiplexor) o ESP.getVcc() (sacrificando el pote).
//  Mientras BATTERY_SENSE_HW sea 0 (Config.h) no hay medida: Battery_available()
//  es false, Battery_percent() devuelve 0xFF ("desconocido") y Battery_isLow()
//  false; no se muestra un 100 % falso. Para activarla: cablear la fuente,
//  rellenar batteryReadRaw() en Battery.cpp y poner BATTERY_SENSE_HW a 1.
//  En el simulador la batería es un canal mockeado (comando .sim "battery").
// ============================================================

bool    Battery_available(); // hay una medida real (o mockeada en el simulador)
uint8_t Battery_percent();   // 0..100, o 0xFF si no hay medida
bool    Battery_isLow();     // aviso con histéresis (BATT_LOW_PCT / BATT_OK_PCT); false sin medida

#endif
