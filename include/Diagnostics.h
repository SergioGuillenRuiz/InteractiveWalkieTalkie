#ifndef DIAGNOSTICS_H
#define DIAGNOSTICS_H

#include <Arduino.h>

// ============================================================
//  Diagnostico para el primer arranque en la placa (Ajustes -> Diagnostico).
//  Una sola pantalla con lo que hay que mirar al probar el hardware: chip LoRa (version SX1276), modo de la radio y RSSI,
//  memoria libre, tiempo de vuelta del bucle, valor crudo del potenciometro (y el minimo/maximo alcanzados), estado vivo
//  de los dos botones, hora, pareja, identificador y tiempo encendido. Salir: B larga (1 s).
// ============================================================

// Medida del tiempo de vuelta del bucle y de la memoria: la llama backgroundTick() en cada vuelta (es barata).
void Diag_tick();

// Pantalla de diagnostico (bloqueante; vuelve al menu principal).
void startDiagnostics();

// Aviso de arranque si el chip LoRa no responde (cableado, alimentacion, antena): lo explica en pantalla y deja elegir
// entre reintentar (B) y seguir sin radio (A). Devuelve al volver a funcionar o al elegir seguir. No hace nada si la radio va.
void Diag_loraBootCheck();

#endif
