# Primer arranque en la placa

Lista de comprobación para cuando conectes por primera vez la placa. **Nada de esto se ha probado todavía en hardware real**: el
firmware está verificado en el simulador y compila para el ESP8266, pero es la primera vez que va a tocar la placa. Por eso trae una
pantalla de **Diagnóstico** y un aviso de arranque si el chip LoRa no contesta: te dicen qué falla sin necesidad de un osciloscopio.

## 0. Antes de enchufar nada

1. **Antena puesta** antes de alimentar el módulo LoRa (emitir sin ella puede dañarlo).
2. **Cableado** según la tabla de [`README.md`](../README.md#conexiones). Los fallos típicos de un primer montaje: NSS/RST/DIO0 cambiados,
   SCK/MISO/MOSI mal puestos, el módulo LoRa alimentado a 5 V (**es de 3,3 V**) o sin masa común.
3. **Primero solo por USB, sin batería.** Si vas a usar batería, lee antes la advertencia de química de
   [`planos/README.md`](../planos/README.md): *"3,2 V LiPo" casi seguro es LiFePO4 y un TP4056 la sobrecarga*.
4. **No mantengas pulsado B** (GPIO0) al encender o al pulsar *reset*: entra en modo de carga y no arranca el programa.
5. **Módulo LoRa de 868/915 MHz** (RFM95W / Ra-01H), no un Ra-02 de 433 MHz: los dos dan `0x12` en el diagnóstico, así que el software no lo detecta.
6. Todo el detalle de alimentación y pines de arranque (SDA alto, NSS sin pull-up), y las medidas con multímetro, en
   [`MONTAJE_ELECTRONICO.md`](MONTAJE_ELECTRONICO.md).

## 1. Compilar y cargar

```bash
pio run -t upload        # compila (platform espressif8266@4.2.1, placa nodemcuv2) y carga
pio device monitor       # registro serie a 115200 baudios (solo SALIDA: el SCL de la pantalla va al pin RX)
```

Esperado en el monitor: `[ID] Equipo #n` y `[LoRa] Módulo iniciado correctamente.` En pantalla: la entrada del hipopótamo (≈ 2 s;
cualquier botón la salta) y el menú principal (*Env · Hist · Jueg*).

## 2. Si sale «LoRa no responde»

El equipo lee el registro de versión del chip (0x42): un SX1276 contesta `0x12`. La pantalla muestra lo leído y la lista de pines:

| Lectura | Causa probable |
|---|---|
| `0x00` o `0xFF` | El chip no contesta por SPI: alimentación (3V3/GND), NSS (D8), SCK/MISO/MOSI (D5/D6/D7) o RST (D0) |
| otro valor | Un chip distinto de SX1276 (SX1278, RFM69…) o MISO con ruido/cable largo |

**B** repite la prueba (tras corregir el cableado, sin reiniciar); **A** sigue sin radio (el menú funciona, pero no se envía nada).

## 3. Diagnóstico

Pantalla principal → **mantén B** 1,5 s → **Ajustes** → pote al medio → **Diagnóstico** (A). Sal con **B larga** (1 s). Qué mirar:

| Línea | Qué debe verse |
|---|---|
| `LoRa SX1276 v12 OK` | Si pone `ERROR reg=0x..`, vuelve al apartado anterior |
| `Radio RX  RSSI -1xx` | En reposo, normalmente entre −100 y −125 dBm; `0` o `−157` es mala señal (antena o chip). Con el otro equipo cerca emitiendo sube de golpe |
| `Heap 3x.xk min …` | Memoria libre y mínima desde que arrancó. Debe quedar por encima de ~20 kB; si cae mucho, avísame con el valor |
| `Bucle 5xms max …` | Tiempo medio de vuelta del bucle principal y máximo de los últimos 10 s. El volcado a la pantalla ocupa ≈ 46 ms: decenas de ms es normal; cientos, no |
| `Pote 512 12..1015` | Valor actual y rango recorrido: mueve el pote de un extremo al otro; debe llegar casi a 0 y casi a 1023 |
| `Botones [A] [B]` | La ficha se rellena mientras pulsas. Si una no reacciona: cable, pull-up o botón |
| `Hora --  Pareja no` | Estado de la hora y del emparejamiento |
| `ID 137  Up 0m42s` | Identificador del equipo (1 byte derivado del chip) y tiempo encendido |
| `Bateria sin medida` | Es lo esperado hoy (ver *Batería*) |

## 4. Prueba con los dos equipos

1. En **los dos**: *Ajustes → Emparejar*. Al salir *«Buscando…»* se encuentran solos; ambas pantallas muestran el **mismo código de 6 dígitos**.
   Si coincide, **A** en las dos. Si **no** coincide, **B**: alguien se interpone o hay otro equipo emparejando cerca.
2. El **corazón** de la barra superior pasa de vacío a lleno cuando se oyen (la baliza sale cada ~30 s).
3. *Env → Instant* con un icono: debe llegar al otro equipo y el hipopótamo lo anunciará; el emisor ve *«Entregado!»*.
4. Aleja los equipos hasta que se pierdan y anota la distancia (con la antena interna esperable menos alcance que con una externa).

## 5. Limitaciones conocidas (por diseño del hardware)

* **Batería:** el único ADC del ESP8266 (A0) lo usa el potenciómetro, así que **no se puede medir la batería** sin hardware extra. El
  firmware **no inventa un 100 %**: no dibuja el medidor propio, no avisa de batería baja y a la pareja le manda «nivel desconocido».
  Para activarlo: cablear una fuente de medida, rellenar `batteryReadRaw()` en `src/Battery.cpp` y poner `BATTERY_SENSE_HW` a 1 en `include/Config.h`.
* **Puerto serie:** el SCL de la pantalla va al pin RX, así que el equipo **no recibe** por serie (solo emite el registro).
* **Hora:** no hay reloj de tiempo real; se pone a mano (*Ajustes → Poner la hora*) y se comparte con la pareja por radio.
* **Antena interna** (funda compacta): menos alcance que una externa.

## 6. Qué contarme si algo falla

La línea que falle del **Diagnóstico**, el registro del monitor serie desde el arranque y, si es un reinicio inesperado, el volcado de
la excepción (con `esp8266_exception_decoder` el monitor ya lo traduce a funciones).
