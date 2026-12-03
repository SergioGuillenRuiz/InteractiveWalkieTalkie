#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Verificacion del MONTAJE de hardware frente al firmware (solo biblioteca estandar de Python).

    python3 tools/verificar_hardware.py

Esto NO mide nada electrico: el montaje real solo se prueba con la placa en la mano (docs/PRIMER_ARRANQUE.md). Lo que hace es
comprobar, por codigo, todo lo que se puede comprobar sin ella:

  1  Netlist (planos/netlist.json): cada pin de cada modulo va a una sola red valida; ningun GPIO se usa dos veces.
  2  Config.h: los pines del firmware coinciden con la netlist; el SPI es el de hardware del ESP8266 (D5/D6/D7).
  3  Reglas del ESP8266: pines de flash, pines de arranque (GPIO0/2/15), GPIO16, UART0 (RX usado como SCL).
  4  Codigo fuente: orden Serial/Wire, pull-ups, interrupciones, LED_BUILTIN, deep sleep, pines "magicos".
  5  Radio: la banda del modulo cubre LORA_FREQUENCY; ocupacion del canal de cada modo frente al 1 % de la UE y al
     limite de +20 dBm del SX1276.
  6  Alimentacion: tension del carril de 3,3 V en cada combinacion quimica + camino; corriente de carga del TP4056;
     autonomia estimada.
  7  Documentacion: README, guia de primer arranque y esquema Wokwi dicen lo mismo que la netlist.

Sale con codigo != 0 si algo falla; los AVISOS son riesgos conocidos que hay que leer, no errores.
"""
import json
import math
import os
import re
import sys

RAIZ = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FALLOS, AVISOS = [], []


def ok(cond, msg, detalle=""):
    print("  [%s] %s%s" % ("OK  " if cond else "FALLA", msg, ("  (" + detalle + ")") if detalle else ""))
    if not cond:
        FALLOS.append(msg)
    return cond


def aviso(msg):
    print("  [AVISO] " + msg)
    AVISOS.append(msg)


def leer(ruta):
    with open(os.path.join(RAIZ, ruta), encoding="utf-8") as f:
        return f.read()


# --- NodeMCU Amica: etiqueta -> GPIO (None = ADC) ---------------------------------------------------------------------------
NODEMCU = {"D0": 16, "D1": 5, "D2": 4, "D3": 0, "D4": 2, "D5": 14, "D6": 12, "D7": 13, "D8": 15, "RX": 3, "TX": 1, "A0": None}
GPIO_A_ETIQUETA = {v: k for k, v in NODEMCU.items() if v is not None}
REDES_POTENCIA = {"3V3", "GND"}
FLASH = {6, 7, 8, 9, 10, 11}                 # GPIO6-11: bus de la flash SPI (SD0..SD3, CMD, CLK): no usables

# Reglas por GPIO: (hecho, consecuencia para este proyecto)
INFO = {1, 16}                                # reglas que se cumplen: solo se informan
REGLAS = {
    0:  "pin de arranque: a nivel BAJO al resetear entra en modo de carga (si B esta pulsado, la placa no arranca)",
    2:  "pin de arranque: debe estar ALTO al resetear (lo aseguran el pull-up de la placa y los del modulo OLED, que casi todos llevan); lleva el LED azul del modulo",
    15: "pin de arranque: debe estar BAJO al resetear (la placa trae un pull-down de 10 k): el modulo LoRa NO puede tener un pull-up en NSS",
    16: "sin interrupciones, sin INPUT_PULLUP, sin PWM ni I2C: aqui solo es una salida (RST del LoRa)",
    3:  "RX del puerto serie: usado como SCL de la pantalla, el equipo no recibe por serie (solo emite el registro)",
    1:  "TX del puerto serie (libre): el registro de arranque a 74880 baudios sale por ahi",
}


def parse_config():
    cfg = leer("include/Config.h") + "\n" + leer("include/MyLora.h")
    d = {}
    for m in re.finditer(r"#define\s+(\w+)\s+([^\s/]+)", cfg):
        d[m.group(1)] = m.group(2)
    return d


def num(v):
    try:
        return int(v)
    except (TypeError, ValueError):
        try:
            return float(v)
        except (TypeError, ValueError):
            return None


# ======================================================================================================================
def t1_netlist(nl):
    print("\n1) Netlist (planos/netlist.json)")
    usados = {}
    for parte, d in nl["partes"].items():
        for pin, red in d["pines"].items():
            ok(red in REDES_POTENCIA or red in NODEMCU, "%s.%s -> %s es un pin valido de la placa" % (parte, pin, red))
            if red not in REDES_POTENCIA:
                usados.setdefault(red, []).append("%s.%s" % (parte, pin))
    for red, pines in sorted(usados.items()):
        ok(len(pines) == 1, "%s lo usa un solo pin" % red, ", ".join(pines))
    lora = nl["partes"]["lora"]["pines"]
    ok(all(k in lora for k in ("VCC", "GND", "NSS", "RESET", "DIO0", "SCK", "MISO", "MOSI")),
       "el LoRa tiene alimentacion, masa y los 6 pines de senal")
    for parte, d in nl["partes"].items():
        v = d.get("tension_max_V")
        if v is not None:
            alim = [r for r in d["pines"].values() if r in ("3V3",)]
            ok(bool(alim) and v >= 3.3, "%s se alimenta de 3V3 y aguanta 3,3 V (maximo %.1f V)" % (parte, v))
    ok(not any(r in ("VIN", "5V", "VU") for d in nl["partes"].values() for r in d["pines"].values()),
       "ninguna senal ni alimentacion de modulo va a 5 V / VIN")
    sin_masa = [p for p, d in nl["partes"].items() if "GND" not in d["pines"].values()]
    ok(not sin_masa, "todos los modulos tienen masa comun", ", ".join(sin_masa))


def t2_config(nl, cfg):
    print("\n2) Config.h frente a la netlist")
    for macro, (parte, pin) in nl["configuracion"].items():
        red = nl["partes"][parte]["pines"][pin]
        gpio = num(cfg.get(macro))
        ok(gpio is not None and NODEMCU.get(red) == gpio,
           "%s = GPIO %s y la netlist lleva %s.%s a %s (GPIO %s)" % (macro, cfg.get(macro), parte, pin, red, NODEMCU.get(red)))
    pot = nl["partes"]["potenciometro"]["pines"]["SIG"]
    ok(cfg.get("POT_PIN") == "A0" and pot == "A0", "el potenciometro va a A0 (unico ADC del ESP8266)")
    lora = nl["partes"]["lora"]["pines"]
    ok((lora["SCK"], lora["MISO"], lora["MOSI"]) == ("D5", "D6", "D7"),
       "SCK/MISO/MOSI del LoRa en D5/D6/D7 = GPIO14/12/13 (el SPI por hardware; SPI.begin() no los cambia)")
    ok(num(cfg.get("OLED_I2C_ADDRESS")) == 0x3C or cfg.get("OLED_I2C_ADDRESS") == "0x3C", "direccion I2C de la pantalla 0x3C")


def t3_reglas(nl, cfg):
    print("\n3) Reglas del ESP8266")
    gpios = {}
    for parte, d in nl["partes"].items():
        for pin, red in d["pines"].items():
            if red in NODEMCU and NODEMCU[red] is not None:
                gpios["%s.%s" % (parte, pin)] = NODEMCU[red]
    ok(not any(g in FLASH for g in gpios.values()), "ningun pin usa GPIO6-11 (bus de la flash)")
    for g in sorted(set(gpios.values())):
        if g in REGLAS:
            quien = ", ".join(k for k, v in gpios.items() if v == g)
            msg = "GPIO%d (%s) en %s: %s" % (g, GPIO_A_ETIQUETA[g], quien, REGLAS[g])
            if g in INFO:
                print("      [nota] " + msg)
            else:
                aviso(msg)
    ok(gpios.get("lora.RESET") == 16, "RST del LoRa en GPIO16 como salida (no se usa para despertar de deep sleep)")
    ok(gpios.get("boton_a.1") not in (15, 16) and gpios.get("boton_b.1") not in (15, 16),
       "los botones no estan en GPIO15/16 (no admiten pull-up interno)")
    libres = [k for k, v in NODEMCU.items() if v is not None and v not in gpios.values()]
    print("      pines de la placa sin usar: %s" % (", ".join(libres) or "ninguno"))


def t4_fuente(nl, cfg):
    print("\n4) Codigo fuente frente al hardware")
    fuentes = {f: leer("src/" + f) for f in os.listdir(os.path.join(RAIZ, "src")) if f.endswith(".cpp")}
    todo = "\n".join(fuentes.values())
    # Serial / Wire: el SCL va al pin RX
    main = fuentes["main.cpp"]
    i_serial, i_disp = main.find("Serial.begin"), main.find("Display_begin()")
    ok(0 <= i_serial < i_disp, "Serial.begin() se llama ANTES que Display_begin() (Wire.begin) en setup(): el UART no le quita RX al I2C")
    ok(todo.count("Serial.begin") == 1 and "Serial.end" not in todo, "Serial.begin() una sola vez y nunca Serial.end()")
    wires = [f for f, t in fuentes.items() if "Wire.begin" in t]
    ok(wires == ["Display.cpp"], "Wire.begin() solo en Display.cpp", ", ".join(wires))
    ok(re.search(r"Wire\.begin\(\s*OLED_SDA\s*,\s*OLED_SCL\s*\)", fuentes["Display.cpp"]) is not None, "Wire.begin(OLED_SDA, OLED_SCL) con las macros de Config.h")
    lecturas = re.findall(r"Serial\.(?:read|readString|readBytes|parseInt|find)\b", todo)
    vaciados = len(re.findall(r"while\s*\(\s*Serial\.available\(\)\s*\)\s*Serial\.read\(\)", todo))
    ok(len(lecturas) == vaciados, "ninguna lectura del puerto serie util (RX es SCL): solo vaciados del buffer", "%d lecturas, %d vaciados" % (len(lecturas), vaciados))
    # pull-ups
    pullups = re.findall(r"pinMode\(\s*(\w+)\s*,\s*INPUT_PULLUP\s*\)", leer("include/Config.h") + todo)
    gp = [num(cfg.get(p, p)) for p in pullups]
    ok(all(g in (4, 0) for g in gp), "INPUT_PULLUP solo en los dos botones (GPIO4 y GPIO0)", str(gp))
    ints = re.findall(r"attachInterrupt\w*\(", todo)
    ok(not ints, "sin interrupciones de GPIO (la radio se consulta por sondeo, DIO0 no es imprescindible)", "%d" % len(ints))
    ok("LED_BUILTIN" not in todo and not re.search(r"pinMode\(\s*2\s*,", todo), "nada toca el LED integrado (GPIO2 = SDA de la pantalla)")
    ok("ESP.deepSleep" not in todo, "sin ESP.deepSleep (GPIO16 esta ocupado por el RST del LoRa, no podria despertar)")
    magicos = re.findall(r"(?:pinMode|digitalRead|digitalWrite)\(\s*(\d+)\s*[,)]", todo)
    ok(not magicos, "ningun pin literal en el codigo (todo por macros de Config.h)", str(magicos))
    lecturas_adc = set(re.findall(r"analogRead\(\s*(\w+)\s*\)", todo))
    ok(lecturas_adc <= {"A0", "POT_PIN", "PIN_VBAT"}, "analogRead() solo sobre A0 (y el canal logico de bateria del simulador)", str(sorted(lecturas_adc)))
    ok("WiFi.mode(WIFI_OFF)" in main, "el modem WiFi se apaga al arrancar (ahorra decenas de mA)")
    ok(re.search(r"setPins\(\s*PIN_LORA_NSS\s*,\s*PIN_LORA_RST\s*,\s*PIN_LORA_DIO0\s*\)", fuentes["MyLora.cpp"]) is not None,
       "LoRa.setPins(NSS, RST, DIO0) con las macros de Config.h")
    ok(cfg.get("BATTERY_SENSE_HW") == "0", "BATTERY_SENSE_HW = 0: sin medida real de bateria, no se inventa un porcentaje")


def airtime_ms(payload, sf, bw=125e3, cr=1, preambulo=8, crc=True):
    """Tiempo en el aire de una trama LoRa (formula de Semtech AN1200.13; cabecera explicita)."""
    tsym = (2 ** sf) / bw * 1000.0
    de = 1 if tsym > 16.0 else 0
    n = max(math.ceil((8 * payload - 4 * sf + 28 + (16 if crc else 0)) / (4.0 * (sf - 2 * de))) * (cr + 4), 0)
    return (preambulo + 4.25) * tsym + (8 + n) * tsym


def t5_radio(nl, cfg):
    print("\n5) Radio")
    f = float(cfg["LORA_FREQUENCY"]) / 1e6 if "E" in cfg["LORA_FREQUENCY"].upper() else float(cfg["LORA_FREQUENCY"])
    lo, hi = nl["partes"]["lora"]["banda_MHz"]
    ok(lo <= f <= hi, "la banda del modulo (%d-%d MHz) cubre LORA_FREQUENCY = %.1f MHz" % (lo, hi, f))
    aviso("el chip de la Ra-02 (SX1278) y el de la Ra-01H/RFM95W (SX1276) contestan igual (version 0x12): el diagnostico NO distingue "
          "un modulo de 433 MHz de uno de 868 MHz; comprueba el rotulado")
    # validacion de la formula con las cifras que ya cita Config.h
    for pl, sf, esperado in ((32, 7, 72), (64, 7, 118), (112, 7, 190), (32, 10, 453)):
        t = airtime_ms(pl, sf)
        ok(abs(t - esperado) <= 1.5, "formula de tiempo en el aire: %d B a SF%d = %.0f ms (Config.h dice %d)" % (pl, sf, t, esperado))
    sf = int(cfg["LORA_SPREADING"])
    baliza = airtime_ms(32, sf) / float(cfg["BEACON_INTERVAL_MS"].rstrip("UL")) * 100
    radar = airtime_ms(32, 10) / (float(cfg["RADAR_PING_MS"].rstrip("UL")) + float(cfg["RADAR_PING_JITTER_MS"].rstrip("UL")) / 2) * 100
    tetris_a = airtime_ms(64, sf) / float(cfg["TETRIS_STATE_MS"].rstrip("UL")) * 100
    tetris_i = airtime_ms(32, sf) / float(cfg["TETRIS_INPUT_MS"].rstrip("UL")) * 100
    print("      ocupacion del canal por equipo: baliza %.2f %%, radar %.0f %% (+20 dBm), Tetris anfitrion %.0f %% / invitado %.0f %%" %
          (baliza, radar, tetris_a, tetris_i))
    ok(baliza < 1.0, "el uso normal (balizas) cumple el 1 %% de ocupacion de la banda de 868 MHz (%.2f %%)" % baliza)
    for nombre, v in (("HippoRadar", radar), ("Tetris 2 jugadores", max(tetris_a, tetris_i))):
        if v > 1.0:
            aviso("%s ocupa ~%.0f %% del canal por equipo: supera el 1 %% de la UE (ETSI EN 300 220, 868,0-868,6 MHz) y, a +20 dBm, "
                  "el 1 %% que el SX1276 admite en esa potencia. Aceptable para pruebas cortas entre dos equipos propios; no para uso continuo" % (nombre, v))
    ok(num(cfg.get("RADAR_TX_DBM")) is not None, "la potencia del radar es una constante de Config.h (RADAR_TX_DBM) y no un 20 enterrado en MyLora.cpp")


def rail(quim, camino):
    """Rango (min, max) de la tension en el carril de 3,3 V para una quimica y un camino de alimentacion."""
    d = camino["dropout_V"]
    if camino["destino"] == "3V3" and d == 0.0:
        return quim["V_min"], quim["V_max"], False                        # directo, sin regular
    reg = lambda v: min(3.3, v - d)
    return reg(quim["V_min"]), reg(quim["V_max"]), True


def t6_alimentacion(nl, cfg):
    print("\n6) Alimentacion")
    a = nl["alimentacion"]
    lim = a["limites"]
    c = nl["consumos_tipicos_mA"]
    pico = c["esp8266_activo_wifi_off"] + c["oled_encendido"] + c["lora_tx_20dBm"]
    print("      pico de consumo (ESP + OLED + LoRa a +20 dBm): %d mA" % pico)
    viables = {}
    for qn, q in a["quimicas"].items():
        for cn, cam in a["caminos"].items():
            lo, hi, reg = rail(q, cam)
            bien = lo >= lim["esp8266_V_min"] and hi <= lim["esp8266_V_max"] + 0.06 and cam["i_max_mA"] >= pico
            marginal = hi > lim["esp8266_V_max"]
            etiqueta = "%s -> %s: carril %.2f-%.2f V%s" % (qn, cn, lo, hi, "" if reg else " (sin regular)")
            print("      [%s] %s" % ("viable " if bien else "NO sirve", etiqueta))
            if bien:
                viables.setdefault(qn, []).append(cn + (" (justo: %.2f V > 3,6 V solo recien cargada)" % hi if marginal else ""))
    for qn in a["quimicas"]:
        ok(bool(viables.get(qn)), "hay al menos un camino de alimentacion viable para %s" % qn, "; ".join(viables.get(qn, [])))
    # lo que NO debe documentarse como valido
    lipo = "LiPo / Li-ion (3,7 V nominal)"
    ok(not any("pin 3V3" in c and "regulador" not in c for c in viables.get(lipo, [])), "una LiPo/Li-ion NUNCA va directa al pin 3V3 (4,2 V > 3,6 V maximo del ESP8266)")
    ok(not any("VIN" in c for c in viables.get(lipo, [])), "una LiPo/Li-ion por VIN no es viable: el AMS1117 pierde ~1,1 V y el carril cae bajo 2,7 V")

    # Cargador
    cap = 500.0                                                         # 502535 = 500 mAh nominales (la tabla del generador)
    for rprog_k in (1.2, 2.4, 4.7):
        i = 1200.0 / rprog_k
        print("      TP4056 con Rprog = %.1f k: %.0f mA = %.1f C sobre %.0f mAh" % (rprog_k, i, i / cap, cap))
    aviso("los TP4056 de China vienen con Rprog = 1,2 k (1000 mA = 2 C sobre una celda de 500 mAh): cambia la resistencia a 2,4 k (500 mA) "
          "o, mejor, 4,7 k (255 mA = 0,5 C). Con LiFePO4 el cargador debe ser especifico (CN3058)")
    aviso("el TP4056 no es un cargador con ruta de alimentacion: mientras carga con el equipo encendido, el consumo (~50 mA) resta de la carga "
          "y con corriente de carga baja puede que nunca termine el ciclo; apaga el equipo para cargar")

    # Autonomia
    util = 0.8 * cap
    despierto = c["esp8266_activo_wifi_off"] + c["oled_encendido"] + c["lora_rx"]
    suspendido = c["esp8266_light_sleep"] + c["lora_rx"]
    print("      autonomia estimada (%.0f mAh utiles de %.0f): pantalla encendida y escuchando %.0f mA = %.1f h; suspendido (pantalla apagada) "
          "%.0f mA = %.0f h; con LORA_DEEP_SLEEP activo ~2 mA = %.0f h" % (util, cap, despierto, util / despierto, suspendido, util / suspendido, util / 2))
    ok(util / despierto >= 6, "al menos 6 h con la pantalla encendida (%.1f h)" % (util / despierto))


def t7_documentacion(nl, cfg):
    print("\n7) Documentacion y esquema Wokwi frente a la netlist")
    readme = leer("README.md")
    filas = [l for l in readme.splitlines() if l.startswith("|")]

    def fila(clave):
        return next((l for l in filas if clave in l), "")
    esperado = {
        "LoRa NSS": ("lora", "NSS"), "LoRa RST": ("lora", "RESET"), "LoRa DIO0": ("lora", "DIO0"),
        "Botón **A**": ("boton_a", "1"), "Botón **B**": ("boton_b", "1"), "OLED SDA": ("oled", "SDA"), "OLED SCL": ("oled", "SCL"),
    }
    for clave, (parte, pin) in esperado.items():
        red = nl["partes"][parte]["pines"][pin]
        l = fila(clave)
        celdas = [c.strip() for c in l.split("|")]
        ok(len(celdas) > 3 and celdas[2] == str(NODEMCU[red]) and celdas[3] == red,
           "README: %s -> GPIO %s / %s" % (clave, NODEMCU[red], red), l.strip()[:60])
    ok("14 / 12 / 13" in readme and "D5 / D6 / D7" in readme, "README: SCK/MISO/MOSI = 14/12/13 = D5/D6/D7")
    ok("Antena" in readme and "antes" in readme, "README: advierte de conectar la antena antes de encender")
    arr = leer("docs/PRIMER_ARRANQUE.md")
    ok("D8" in arr and "D5/D6/D7" in arr and "D0" in arr, "guia de primer arranque: cita NSS=D8, RST=D0 y SPI D5/D6/D7")

    # Wokwi
    d = json.load(open(os.path.join(RAIZ, "planos", "diagramaFisicoReal.json"), encoding="utf-8"))
    conex = {}
    for a, b, *_ in d["connections"]:
        conex.setdefault(b.split(":")[0], {})[b.split(":")[1]] = a.split(":")[1]
    mapa = {"boton_a": ("btn_morse", {"1": "1.l", "2": "2.l"}), "boton_b": ("btn_finish", {"1": "1.l", "2": "2.l"}),
            "oled": ("oled", {}), "potenciometro": ("pot", {})}
    for parte, (wid, pines) in mapa.items():
        for pin, red in nl["partes"][parte]["pines"].items():
            w = pines.get(pin, pin)
            ok(conex.get(wid, {}).get(w) == red, "Wokwi: %s.%s -> %s" % (wid, w, red), str(conex.get(wid, {}).get(w)))
    etiqueta = next((p["attrs"]["text"] for p in d["parts"] if p["id"] == "lora_label"), "")
    for pin, red in nl["partes"]["lora"]["pines"].items():
        if pin in ("VCC", "GND"):
            continue
        g = NODEMCU[red]
        ok(("(%s)" % red) in etiqueta and ("Pin %d" % g) in etiqueta, "Wokwi: la etiqueta del LoRa recoge %s -> %s (GPIO %d)" % (pin, red, g))
    ok("3V3" in etiqueta and "GND" in etiqueta, "Wokwi: la etiqueta del LoRa recoge 3V3 y GND")


def main():
    print("Verificacion del montaje de hardware (netlist, Config.h, reglas del ESP8266, radio, alimentacion y documentacion)")
    nl = json.load(open(os.path.join(RAIZ, "planos", "netlist.json"), encoding="utf-8"))
    cfg = parse_config()
    t1_netlist(nl)
    t2_config(nl, cfg)
    t3_reglas(nl, cfg)
    t4_fuente(nl, cfg)
    t5_radio(nl, cfg)
    t6_alimentacion(nl, cfg)
    t7_documentacion(nl, cfg)
    print("\nResultado: %d fallo(s), %d aviso(s)" % (len(FALLOS), len(AVISOS)))
    for f in FALLOS:
        print("   FALLA: " + f)
    return 1 if FALLOS else 0


if __name__ == "__main__":
    sys.exit(main())
