# Montaje electrónico: conexiones, alimentación y casos límite

Documento de referencia del cableado y de lo que se ha comprobado **sin la placa**. Las conexiones salen de una única fuente,
[`planos/netlist.json`](../planos/netlist.json); `python3 tools/verificar_hardware.py` la contrasta con `include/Config.h`, el README,
la guía de primer arranque, el esquema Wokwi y el código (0 fallos; los avisos son decisiones tuyas, ver §2 y §4).

> **Lo que NO se ha podido hacer:** medir nada en una placa real (tensiones, corrientes, ruido, alcance). Todo lo de abajo está
> verificado en software (simulador, análisis estático, compilación con el toolchain del ESP8266) o calculado con valores típicos de
> hoja de datos. La lista de medidas que sí tienes que hacer con un multímetro está en §6.

## 1. Esquema completo

| Pieza | Pin de la pieza | Pin NodeMCU | GPIO | Nota |
|---|---|---|---|---|
| LoRa SX1276 | VCC · GND | 3V3 · GND | | **3,3 V**, nunca 5 V |
| | NSS | D8 | 15 | sin resistencia de pull-up (ver §3) |
| | RESET | D0 | 16 | |
| | DIO0 | D1 | 5 | el firmware lo lee por sondeo (sin interrupciones) |
| | SCK · MISO · MOSI | D5 · D6 · D7 | 14 · 12 · 13 | SPI por hardware |
| | DIO1–DIO5 | sin conectar | | no se usan |
| | ANT | antena interna | | **conectar antes de alimentar** |
| OLED SH1107 128×128 | VCC · GND | 3V3 · GND | | I²C, dirección `0x3C` |
| | SDA | D4 | 2 | |
| | SCL | RX | 3 | el equipo no puede recibir por serie |
| Botón A (Morse) | 1 · 2 | D2 · GND | 4 | pull-up interno |
| Botón B (Finish) | 1 · 2 | D3 · GND | 0 | **no lo mantengas al encender** (GPIO0) |
| Potenciómetro lineal 10 kΩ | extremos · cursor | 3V3 y GND · A0 | A0 | el único ADC |

El NodeMCU Amica ya trae el divisor de A0 (el ADC admite 0–3,3 V a través de él); con 3V3 en un extremo del pote, el recorrido es 0–1023.

## 2. Alimentación

```
USB-carga ─► TP4056 (+DW01) ─► batería ─► interruptor ─┬─ LiFePO4 ──────────────────► pin 3V3
                                                       └─ LiPo / Li-ion ─► MCP1700-3302 ─► pin 3V3
```

Verificado por cálculo (`tools/verificar_hardware.py`, §6 del script; ESP8266: 2,7–3,6 V reales por la flash del módulo):

| Química | Camino | Resultado |
|---|---|---|
| LiFePO4 (2,8–3,65 V) | directa a 3V3 | **válido**; solo marginal con la celda cargándose a 3,65 V (el ESP8266 admite 3,6 V) |
| LiPo / Li-ion (3,0–4,2 V) | a 3V3 sin regulador | **prohibido**: 4,2 V mata el ESP8266 y el LoRa |
| LiPo / Li-ion | a VIN (AMS1117) | **no viable**: el AMS1117 pierde ~1,1 V y el carril cae bajo 2,7 V en cuanto la celda baja de ~3,8 V |
| LiPo / Li-ion | regulador de baja caída (MCP1700-3302, 250 mA) → 3V3 | **válido**; pico estimado ≈ 158 mA (CPU 18 + OLED 20 + LoRa TX a +20 dBm 120) |

Cosas que te van a morder si no las haces:

1. **Resistencia del TP4056.** Los módulos baratos traen `Rprog = 1,2 kΩ` = **1 A** (2 C sobre una celda de 500 mAh). Cámbiala:
   `I = 1200 / Rprog(kΩ)` → 2,4 kΩ = 500 mA (1 C), **4,7 kΩ = 255 mA (0,5 C, recomendado)**. Ajusta a la capacidad de *tu* celda.
2. **Química.** «3,2 V LiPo» es casi seguro LiFePO4: **no la cargues con un TP4056** (4,2 V); usa un cargador específico (CN3058 o similar,
   3,65 V). Detalle en [`planos/README.md`](../planos/README.md).
3. **Carga con el equipo apagado.** El TP4056 no tiene ruta de alimentación: con el equipo encendido el consumo (~50 mA) resta de la carga
   y, con corriente baja, puede que no termine el ciclo.
4. **Programar con el interruptor abierto.** Con USB del NodeMCU y la batería conectadas a la vez al pin 3V3, el AMS1117 y la celda se
   alimentan mutuamente. Abre el interruptor (batería desconectada) siempre que enchufes el USB del NodeMCU.
5. **Condensadores:** 1 µF a la entrada y a la salida del MCP1700 y **100–470 µF junto al módulo LoRa** (la ráfaga de TX a +20 dBm es de ~120 mA).
6. **Autonomía estimada** (celda de 500 mAh, 80 % útil, consumos típicos): ≈ **8 h** con la pantalla encendida escuchando, ≈ **33 h**
   suspendido. Son cálculos, no medidas: mide el consumo real (§6).
7. El firmware **no puede medir la batería** (A0 es del potenciómetro): no inventa un porcentaje (ver `BATTERY_SENSE_HW` en `Config.h`).

## 3. Pines delicados del ESP8266 (arranque)

| Pin | Regla del chip | Cómo queda en este montaje |
|---|---|---|
| GPIO0 (D3, botón B) | a masa al arrancar = modo de carga | solo si mantienes B al encender o al reiniciar |
| GPIO2 (D4, OLED SDA) | debe estar **alto** al arrancar | lo mantienen los pull-ups del módulo OLED (4,7–10 kΩ). Si el tuyo no los lleva, pon 4,7 kΩ de SDA a 3V3 |
| GPIO15 (D8, LoRa NSS) | debe estar **bajo** al arrancar | la NodeMCU trae su pull-down; **no añadas un pull-up en NSS** |
| GPIO16 (D0, LoRa RESET) | sin interrupciones ni `INPUT_PULLUP` | solo se usa como salida |
| GPIO3 (RX, OLED SCL) | es el RX del puerto serie | **[Probable]** con el USB conectado el chip USB-serie también maneja esta línea: si la pantalla se ve con ruido *solo* con el cable de programación puesto, es esto; desconéctalo para usar el equipo |
| GPIO1 (TX) | log serie | libre, solo emite |
| GPIO6–11 | flash interna | no se usan |

## 4. Módulo LoRa correcto

El firmware emite en **868 MHz**. Necesitas un módulo **SX1276 de 868/915 MHz (RFM95W o Ra-01H)**. Un **Ra-02** (SX1278, 433 MHz) también
responde `0x12` en el registro de versión: el diagnóstico diría «LoRa SX1276 v12 OK» y, aun así, el alcance sería mínimo (la red de adaptación
y el filtro son de 433 MHz). Mira la serigrafía: debe decir 868/915 MHz. La banda del chip no se puede comprobar por software.

Límites legales (UE, 868 MHz): el chat ocupa ~0,3 % del canal y cabe; el **radar** (≈ 34 %) y **Tetris 2J** (≈ 26–35 %) superan con mucho el 1 %
de la sub-banda 868,0–868,6 MHz mientras se juega. Es uso privado de prueba y queda bajo tu responsabilidad; `RADAR_TX_DBM` (`Config.h`,
20 dBm) y `LORA_POWER` (`MyLora.h`, 17 dBm) bajan la potencia con una línea.

## 5. Qué se ha verificado y cómo repetirlo

| Qué | Comando | Resultado |
|---|---|---|
| Netlist ↔ `Config.h` ↔ README ↔ guía ↔ Wokwi ↔ código | `python3 tools/verificar_hardware.py` | 0 fallos, 9 avisos |
| Batería completa del simulador (64 bit) | `cd sim/linux && ./run_tests.sh` | todas las suites en verde |
| Igual, con `int`/`long` de 32 bits como el ESP8266 | `SIM_M32=1 ./run_tests.sh` | todas en verde |
| Desbordamiento de `millis()` (49,7 días) y de su mitad con signo (24,8 días) | `./rollover_tests.sh` | 7 desfases, todas en verde |
| Desgaste de la flash (3 h sin hora + 1 h de balizas + 10 mensajes) | `sim/scripts/flash_wear.sim` | ≤ 6 / 10 / 24 escrituras |
| Fallos de pulsadores y potenciómetro | `sim/scripts/hw_faults.sim` | rebote, ruido en el límite de dos opciones, botón atascado |
| Compilación para ESP8266 (core 3.1.2, `nodemcuv2`) | `pio run` (aquí con el toolchain oficial de Xtensa) | sin errores |

Fallos reales que salieron de esta revisión (corregidos):

* **`Lora_busy()` se quedaba «ocupado» para siempre a los 24,8 días** (comparación con signo contra un instante a 0): el equipo dejaba de emitir.
* **El emparejamiento no emitía nunca pasados 24,8 días** (`nextTx = 0`).
* **Escritura inútil en flash cada 30 min** con la hora sin poner (`Clock_tickPersist`).
* ~10 comparaciones de plazos más pasadas a un helper seguro frente al desbordamiento (`timeReached()` en `Config.h`).

### Límites del ESP8266 medidos con el toolchain real

| Recurso | Uso | Margen |
|---|---|---|
| Pila del bucle (`cont`, 4 KB) | peor camino estático ≈ **2,7 KB** (`loop → handleIdle → startSettings → startPairing → Pairing_derive → x25519 → fM`; el mayor marco es `Crypto_x25519`, 1,7 KB) | ≈ 1,3 KB. No cuenta llamadas por puntero ni las propias del core: **[Probable]** que sobre |
| RAM estática (`data+rodata+bss`) | 47,9 KB de 80 KB, casi todo del SDK | ≈ 34 KB para montón y pila; el Diagnóstico muestra `Heap` y su mínimo |
| IRAM | 26 KB de 32 KB | 6 KB |
| Flash de programa | ≈ 406 KB (irom0) + 26 KB | holgado en 4 MB |
| EEPROM emulada | `EE_TOTAL_SIZE` = 1867 B de 2048 (compilación falla si se pasa) | |

## 6. Medidas que tienes que hacer tú (la placa no se puede probar desde aquí)

1. **Continuidad** (multímetro) de cada fila del §1 antes de dar tensión, y que no haya cortos entre 3V3 y GND.
2. **Tensión en 3V3** con batería llena y casi vacía, y **durante una emisión** (envía un mensaje): no debe bajar de 2,9 V ni subir de 3,5 V.
3. **Consumo** en reposo, con la pantalla encendida y emitiendo (en serie con la batería); compáralo con §2 y con `ENABLE_CPU_LIGHT_SLEEP`.
4. **Corriente de carga** del TP4056 tras cambiar `Rprog`, y que el LED cambie al terminar.
5. **Alcance** con los dos equipos y la antena interna (§4 de [`PRIMER_ARRANQUE.md`](PRIMER_ARRANQUE.md)).
6. **Suspensión ligera (`ENABLE_CPU_LIGHT_SLEEP = 1`)**: es la única parte del firmware que no existe en el simulador (usa las funciones
   `wifi_fpm_*` del SDK). Si el equipo no despierta con los botones, ponla a `0` en `include/Config.h`: solo cuesta batería.

## 7. Casos límite y qué hace el equipo

| Situación | Comportamiento (verificado en el simulador) |
|---|---|
| Botón A o B atascado / mantenido desde el arranque | envía **un** mensaje (más sus 3 reintentos y las balizas de 30 s) y espera a que lo sueltes; sin ráfagas. **No se apaga la pantalla mientras siga atascado** (consume), así que no es un fallo silencioso |
| Rebote del pulsador (3 flancos en 8 ms) | cuenta como una pulsación |
| Potenciómetro con ruido de ±4 cuentas en el límite entre opciones | la selección no salta |
| Potenciómetro que no llega a 1023 | la última opción de cada menú se alcanza con una lectura de ≈ 880–900 |
| Módulo LoRa ausente o mal cableado | aviso al arrancar con lo leído y la lista de pines; el menú sigue funcionando |
| Equipo encendido > 49,7 días | sin fallos (probado con desfases de `millis()` en 32 bits) |
| Hora sin poner | no escribe en flash |
| Flash (EEPROM) | con la hora puesta: 1 escritura cada 30 min (`PERSIST_INTERVAL_S`, `Clock.cpp`) y otra por mensaje recibido, siempre en el mismo sector. Encendido 24 h/día son ~50 al día: **[Probable]** ≈ 7 meses si la flash aguanta solo 10 000 ciclos (mínimo garantizado) y ≈ 6 años con los 100 000 típicos; con 8 h de uso diario, ×3. Sube `PERSIST_INTERVAL_S` si te preocupa |
| Batería | sin medida: no hay aviso de batería baja; el equipo se apagará solo al caer la tensión |
