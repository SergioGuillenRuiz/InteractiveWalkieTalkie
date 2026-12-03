#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""
Generador de la funda compacta del walkie-talkie.

Sin dependencias externas (solo numpy y Pillow): modela la funda por voxeles (0,1 mm en el plano, 0,2 mm en altura = una
capa de impresion), extrae la malla con caras fusionadas y escribe STL binarios y una vista previa PNG.

    python3 planos/generar_funda.py            # genera los STL y la vista previa en planos/
    python3 planos/generar_funda.py --medidas  # solo escribe el resumen de medidas

REGLA: toda la electronica va DENTRO de la funda (bateria, cargador, LoRa y su antena, NodeMCU, OLED, pulsadores, potenciometro
e interruptor). Lo unico que sale al exterior son los dos cables USB (carga y programacion) y los mandos (pulsadores,
deslizador y palanca del interruptor).

Todas las medidas de los modulos estan en la tabla MODULOS: son las NOMINALES de los componentes genericos del BOM
(NodeMCU Amica, OLED 1,5" SH1107, LoRa SX1276 de 868/915 MHz tipo RFM95W/Ra-01H, LiPo plana 502535, cargador tipo TP4056). Mide los tuyos con un
calibre y cambia la tabla si difieren; el resto de la funda se recalcula sola y el script avisa si algo choca.

Disposicion (de la cara al fondo), todo apilado para miniaturizar:
   cara    : OLED (izquierda) y botones + deslizador (columna derecha)
   media   : BANDEJA (pieza aparte, se imprime plana) con el NodeMCU encima, la antena interna junto a la pared superior y el
             interruptor en la pared izquierda
   fondo   : bateria (de canto, a la izquierda), cargador (USB en la pared derecha) y modulo LoRa (arriba a la derecha)
"""
import argparse
import math
import os
import struct
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))

# ----------------------------------------------------------------------------------------------------------------------
#  Medidas (mm). Ancho x alto x grueso de cada modulo.
# ----------------------------------------------------------------------------------------------------------------------
MODULOS = {
    "oled":    dict(w=36.0, h=38.0, t=4.0,  nota="OLED 1,5\" 128x128 (SH1107), placa completa con cristal"),
    "mcu":     dict(w=48.3, h=25.6, t=5.4,  nota="NodeMCU Amica (ESP8266) sin patillas: placa 1,6 + modulo ESP-12 3,3 + soldaduras"),
    "lora":    dict(w=17.0, h=16.0, t=3.6,  nota="Modulo LoRa SX1276 868/915 MHz tipo RFM95W / Ra-01H (NO Ra-02: es de 433 MHz)"),
    "bateria": dict(w=35.0, h=25.0, t=5.2,  nota="LiPo plana 502535 (5 x 25 x 35 mm); se coloca girada (lado corto en X)"),
    "cargador": dict(w=26.0, h=17.0, t=4.8, nota="Cargador de bateria tipo TP4056 con USB (micro o C): 26 x 17 mm; el USB a ras de la pared derecha"),
    "interruptor": dict(w=9.0, h=4.0, t=3.6, nota="Interruptor deslizante de bateria (cuerpo 9 x 4 x 3,6 mm; la palanca asoma por la pared izquierda)"),
    "potenciometro": dict(w=9.0, h=17.0, t=4.5, nota="Potenciometro deslizante de bajo perfil, recorrido ~12 mm (se pega bajo la tapa, detras de la ranura)"),
}
ANTENA = dict(h=5.8, t=5.2, nota="Franja libre de metal pegada a la pared superior (muelle de 868 MHz o antena FPC adhesiva)")
BANDEJA = 1.6            # grosor de la bandeja intermedia (pieza aparte)
COLUMNA = 3.0            # lado de las columnas que sostienen la bandeja
BOTON_AGUJERO = 4.8      # cuadrado por donde asoma el pulsador (el mismo de la funda original)
BOTON_CUERPO = 6.0       # pulsador tactil 6 x 6
RANURA = (1.8, 13.8)     # ranura del potenciometro (ancho x largo), como la original
VENTANA = 29.4           # ventana del OLED (area activa 27 mm + holgura)
PARED = 1.6
SUELO = 1.6
PIEL = 1.6               # grosor de la tapa
HOLG = 0.4               # holgura entre modulos
USB_W = 12.6             # abertura de los USB (ancho, Y): holgura sobre el sobremoldeado de un enchufe USB-C (12,35 mm)
USB_H = 6.8              # abertura de los USB (alto, Z): 1,0 mm de tabique entre las dos aberturas
POSTE = 4.6              # poste de las esquinas (tornillo M2 autorroscante)
COL_CTRL = 14.0          # ancho de la columna de controles
RADIO_EXT = 3.0
PX = 0.1                 # voxel en el plano
PZ = 0.2                 # voxel en altura (una capa)


def snap(v, q):
    return round(v / q) * q


# ----------------------------------------------------------------------------------------------------------------------
#  Geometria derivada
# ----------------------------------------------------------------------------------------------------------------------
def geometria():
    g = {}
    m = MODULOS
    ow = m["oled"]["w"] + 2 * HOLG
    bat_x, bat_y = m["bateria"]["h"], m["bateria"]["w"]               # girada: el lado corto va en X
    ix_cara = POSTE + ow + COL_CTRL
    ix_fondo = POSTE + HOLG + bat_x + HOLG + m["cargador"]["w"]        # bateria | cargador (con su USB en la pared derecha)
    g["IX"] = round(max(ix_cara, ix_fondo), 1)
    iy_bat = bat_y + HOLG + ANTENA["h"] + 2 * HOLG                       # la bateria no invade la franja de la antena
    iy_der = 2 * HOLG + m["lora"]["h"] + m["cargador"]["h"] + (POSTE + HOLG)       # LoRa + cargador (el cargador toca la pared derecha: sin chocar con los postes)
    g["IY"] = round(max(m["oled"]["h"] + 2 * HOLG, m["mcu"]["h"] + 2 * HOLG, iy_bat, iy_der), 1)
    g["OX"] = round(g["IX"] + 2 * PARED, 1)
    g["OY"] = round(g["IY"] + 2 * PARED, 1)
    # alturas (desde la base)
    z = {}
    z["suelo"] = SUELO
    z["bat0"] = snap(SUELO + HOLG, PZ)
    z["bat1"] = snap(z["bat0"] + max(m["bateria"]["t"], m["cargador"]["t"], m["lora"]["t"]), PZ)
    z["band0"] = snap(z["bat1"] + HOLG, PZ)                              # cara inferior de la bandeja
    z["mcu0"] = snap(z["band0"] + BANDEJA, PZ)                           # cara superior de la bandeja = base del NodeMCU
    z["mcu1"] = snap(z["mcu0"] + m["mcu"]["t"], PZ)
    z["oled0"] = snap(z["mcu1"] + HOLG, PZ)
    z["oled1"] = snap(z["oled0"] + m["oled"]["t"], PZ)
    z["borde"] = snap(z["oled1"] + 0.2, PZ)                              # borde superior de las paredes
    z["tapa1"] = snap(z["borde"] + PIEL, PZ)                             # cara exterior de la tapa
    g["z"] = z
    g["H"] = z["tapa1"]
    return g


G = geometria()
IX, IY, OX, OY, Z = G["IX"], G["IY"], G["OX"], G["OY"], G["z"]
HX, HY = IX / 2, IY / 2                      # semi-interior

# Posiciones (centro de la funda = origen). X hacia la derecha (columna de controles), Y hacia arriba.
OLED_X0 = -HX + POSTE                        # borde izquierdo del hueco del OLED
OLED_X1 = OLED_X0 + MODULOS["oled"]["w"] + 2 * HOLG
OLED_CX = (OLED_X0 + OLED_X1) / 2
CTRL_X = round((OLED_X1 + 1.2 + (HX - POSTE)) / 2, 1)  # eje de pulsadores y ranura: entre la lengueta del OLED y los postes
BTN_Y = (round(HY - 6.4, 1), round(HY - 14.9, 1))
SLOT_Y = round(-HY + 9.9, 1)
# capa media (sobre la bandeja)
MCU_X1 = HX                                  # el USB queda a ras de la pared derecha
MCU_X0 = MCU_X1 - MODULOS["mcu"]["w"]
# capa del fondo
BAT_W, BAT_L = MODULOS["bateria"]["h"], MODULOS["bateria"]["w"]       # (X, Y) de la bateria girada
BAT_X0 = -HX + POSTE + HOLG                  # a la derecha del poste izquierdo
BAT_X1 = BAT_X0 + BAT_W
BAT_Y0 = -HY + HOLG
BAT_Y1 = BAT_Y0 + BAT_L
LORA_X0 = BAT_X1 + HOLG
LORA_X1 = LORA_X0 + MODULOS["lora"]["w"]
LORA_Y1 = HY - HOLG
LORA_Y0 = LORA_Y1 - MODULOS["lora"]["h"]
CAR_X1 = HX                                  # USB del cargador a ras de la pared derecha
CAR_X0 = CAR_X1 - MODULOS["cargador"]["w"]
CAR_Y1 = LORA_Y0 - HOLG
CAR_Y0 = CAR_Y1 - MODULOS["cargador"]["h"]
CAR_YC = (CAR_Y0 + CAR_Y1) / 2
Z_USB_CARGADOR = Z["bat0"] + 1.0 + 1.3       # eje del conector USB del cargador
Z_USB_MCU = Z["mcu0"] + 1.6 + 1.3            # eje del micro-USB del NodeMCU (placa de 1,6 + mitad del conector)
# antena interna y interruptor (capa media)
ANT_X0, ANT_X1 = -HX + POSTE + HOLG, HX - POSTE - HOLG
ANT_Y0, ANT_Y1 = HY - ANTENA["h"], HY
SW_Y = 0.0
SW_X0, SW_X1 = -HX, -HX + MODULOS["interruptor"]["h"]
# columnas que sostienen la bandeja (en huecos libres del fondo): (x0, x1, y0, y1)
_c = COLUMNA
COLUMNAS = [
    (-HX + 1.0, -HX + 1.0 + _c, -9.0, -9.0 + _c),
    (-HX + 1.0, -HX + 1.0 + _c, 6.0, 6.0 + _c),
    (HX - 1.0 - _c, HX - 1.0, 8.0, 8.0 + _c),
    (LORA_X1 + 1.0, LORA_X1 + 1.0 + _c, -HY + 2.0, -HY + 2.0 + _c),
]
# ventanas de cableado de la bandeja (x0, x1, y0, y1)
VENTANAS = [
    (-HX + 2.2, -HX + 6.2, 9.5, 14.0),                            # sube los cables de la bateria hacia el interruptor y la placa
    (LORA_X0 + 1.0, LORA_X0 + 10.0, -HY + 1.4, -HY + 5.0),        # hacia el cargador (deja 1,0 mm de borde: sin paredes de 0,6 mm)
]


# ----------------------------------------------------------------------------------------------------------------------
#  Rejilla de voxeles
# ----------------------------------------------------------------------------------------------------------------------
class Rejilla:
    """Solido voxelizado V[x, y, z]; el origen (0,0) de la funda queda en el centro de la rejilla."""

    def __init__(self, ancho, alto, h):
        self.nx = int(round(ancho / PX)) + 2
        self.ny = int(round(alto / PX)) + 2
        self.nz = int(round(h / PZ)) + 1
        self.V = np.zeros((self.nx, self.ny, self.nz), bool)
        self.x0 = -self.nx * PX / 2
        self.y0 = -self.ny * PX / 2
        self.xs = self.x0 + (np.arange(self.nx) + 0.5) * PX
        self.ys = self.y0 + (np.arange(self.ny) + 0.5) * PX

    def _sl(self, a0, a1, o, n, q):
        i0 = int(round((a0 - o) / q))
        i1 = int(round((a1 - o) / q))
        return max(0, min(i0, i1)), min(n, max(i0, i1))

    def caja(self, x0, x1, y0, y1, z0, z1, val=True):
        a, b = self._sl(x0, x1, self.x0, self.nx, PX)
        c, d = self._sl(y0, y1, self.y0, self.ny, PX)
        e, f = self._sl(z0, z1, 0.0, self.nz, PZ)
        self.V[a:b, c:d, e:f] = val

    def mascara_rect_red(self, ancho, alto, radio, cx=0.0, cy=0.0):
        dx = np.abs(self.xs - cx)[:, None] - (ancho / 2 - radio)
        dy = np.abs(self.ys - cy)[None, :] - (alto / 2 - radio)
        d = np.hypot(np.maximum(dx, 0), np.maximum(dy, 0)) + np.minimum(np.maximum(dx, dy), 0)
        return d <= radio

    def extruir(self, mask, z0, z1, val=True):
        e, f = self._sl(z0, z1, 0.0, self.nz, PZ)
        self.V[:, :, e:f][mask] = val

    def cilindro(self, eje, c1, c2, radio, a0, a1, val=False):
        """Cilindro macizo/hueco. eje 'z': centro (x=c1, y=c2) y altura a0..a1; 'y': (x=c1, z=c2) y y a0..a1; 'x': (y=c1, z=c2)."""
        X, Y = np.meshgrid(self.xs, self.ys, indexing="ij")
        zs = (np.arange(self.nz) + 0.5) * PZ
        if eje == "z":
            m2 = (X - c1) ** 2 + (Y - c2) ** 2 <= radio ** 2
            e, f = self._sl(a0, a1, 0.0, self.nz, PZ)
            self.V[:, :, e:f][m2] = val
        elif eje == "y":
            ia, ib = self._sl(a0, a1, self.y0, self.ny, PX)
            m2 = (self.xs[:, None] - c1) ** 2 + (zs[None, :] - c2) ** 2 <= radio ** 2
            self.V[:, ia:ib, :][m2[:, None, :].repeat(ib - ia, 1)] = val
        else:
            ia, ib = self._sl(a0, a1, self.x0, self.nx, PX)
            m2 = (self.ys[:, None] - c1) ** 2 + (zs[None, :] - c2) ** 2 <= radio ** 2
            self.V[ia:ib, :, :][m2[None, :, :].repeat(ib - ia, 0)] = val


# ----------------------------------------------------------------------------------------------------------------------
#  Piezas
# ----------------------------------------------------------------------------------------------------------------------
def poste_rect(signo_x, signo_y):
    x1 = signo_x * HX
    x0 = signo_x * (HX - POSTE)
    y1 = signo_y * HY
    y0 = signo_y * (HY - POSTE)
    return min(x0, x1), max(x0, x1), min(y0, y1), max(y0, y1)


def crear_base():
    r = Rejilla(OX, OY, Z["borde"])
    ext = r.mascara_rect_red(OX, OY, RADIO_EXT)
    inte = r.mascara_rect_red(IX, IY, max(RADIO_EXT - PARED, 0.6))
    r.extruir(ext, 0, Z["borde"])
    r.extruir(inte, Z["suelo"], Z["borde"] + PZ, False)
    # postes de las esquinas (tornillos M2 autorroscantes)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x0, x1, y0, y1 = poste_rect(sx, sy)
            r.caja(x0, x1, y0, y1, Z["suelo"], Z["borde"])
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            r.cilindro("z", cx, cy, 0.9, Z["borde"] - 7.0, Z["borde"] + PZ, False)
    # columnas que sostienen la bandeja (la bandeja apoya encima; no cargan nada del fondo)
    for x0, x1, y0, y1 in COLUMNAS:
        r.caja(x0, x1, y0, y1, Z["suelo"], Z["band0"])
    # topes bajos que sujetan bateria, LoRa y cargador (no se mueven aunque se sacuda la funda)
    r.caja(BAT_X0 + 6, BAT_X1 - 6, BAT_Y1 + 0.2, BAT_Y1 + 1.4, Z["suelo"], Z["suelo"] + 2.4)
    r.caja(BAT_X0 - 1.4, BAT_X0 - 0.2, -2.0, 2.0, Z["suelo"], Z["suelo"] + 2.4)
    r.caja(LORA_X1 + 0.2, LORA_X1 + 1.2, LORA_Y0 + 4, LORA_Y1 - 4, Z["suelo"], Z["suelo"] + 2.0)
    r.caja(CAR_X0 + 6, CAR_X1 - 6, CAR_Y0 - 1.4, CAR_Y0 - 0.2, Z["suelo"], Z["suelo"] + 2.0)
    # USB del cargador (pared derecha, a la altura de su conector) y USB del NodeMCU (encima, sobre la bandeja).
    # Las aberturas dejan pasar el sobremoldeado del enchufe, no solo el metal del conector.
    zc, zm = Z_USB_CARGADOR, Z_USB_MCU
    r.caja(HX - 0.2, HX + PARED + 0.2, CAR_YC - USB_W / 2, CAR_YC + USB_W / 2, snap(zc - USB_H / 2, PZ), snap(zc + USB_H / 2, PZ), False)
    r.caja(HX - 0.2, HX + PARED + 0.2, -USB_W / 2, USB_W / 2, snap(zm - USB_H / 2, PZ), snap(zm + USB_H / 2, PZ), False)
    # palanca del interruptor (pared izquierda)
    zs = Z["mcu0"] + MODULOS["interruptor"]["t"] / 2
    r.caja(-HX - PARED - 0.2, -HX + 0.2, SW_Y - 1.8, SW_Y + 1.8, snap(zs - 0.9, PZ), snap(zs + 0.9, PZ), False)
    return r


def crear_bandeja():
    """Bandeja intermedia (pieza aparte, se imprime plana): sostiene el NodeMCU y separa la capa media del fondo."""
    r = Rejilla(OX, OY, Z["mcu0"] + 1.6)
    plano = r.mascara_rect_red(IX - 0.8, IY - 0.8, max(RADIO_EXT - PARED, 0.6))
    for sx in (-1, 1):                                            # muescas para los postes
        for sy in (-1, 1):
            x0, x1, y0, y1 = poste_rect(sx, sy)
            plano &= ~((r.xs[:, None] > x0 - 0.5) & (r.xs[:, None] < x1 + 0.5) & (r.ys[None, :] > y0 - 0.5) & (r.ys[None, :] < y1 + 0.5))
    for x0, x1, y0, y1 in VENTANAS:                               # ventanas de cableado
        plano &= ~((r.xs[:, None] > x0) & (r.xs[:, None] < x1) & (r.ys[None, :] > y0) & (r.ys[None, :] < y1))
    r.extruir(plano, Z["band0"], Z["mcu0"])
    # topes que centran el NodeMCU (sin tocarlo: 0,2 mm de holgura)
    h = MODULOS["mcu"]["h"] / 2
    for sy in (-1, 1):
        r.caja(MCU_X0 - 1.2, MCU_X0 - 0.2, sy * (h - 3.5) - 1.5, sy * (h - 3.5) + 1.5, Z["mcu0"], Z["mcu0"] + 1.6)   # extremo izquierdo
        yy = sy * (h + 0.2)
        r.caja(MCU_X0 + 10, MCU_X0 + 16, min(yy, yy + sy * 1.0), max(yy, yy + sy * 1.0), Z["mcu0"], Z["mcu0"] + 1.6)    # laterales
    return r


def crear_tapa():
    """Tapa en posicion de montaje (z de la funda); al imprimir se voltea (ver placa_impresion)."""
    r = Rejilla(OX, OY, Z["tapa1"])
    ext = r.mascara_rect_red(OX, OY, RADIO_EXT)
    r.extruir(ext, Z["borde"], Z["tapa1"])
    # pestana de centrado: anillo que entra en el hueco (2 capas de alto), sin tocar los postes
    anillo = r.mascara_rect_red(IX - 0.4, IY - 0.4, max(RADIO_EXT - PARED, 0.6)) & ~r.mascara_rect_red(IX - 3.0, IY - 3.0, 0.6)
    libres = np.ones_like(anillo)
    libres &= ((r.xs[:, None] >= OLED_X1) | (r.xs[:, None] <= OLED_X0)) & np.ones((1, r.ny), bool)   # sin pestana sobre el OLED
    for sx in (-1, 1):
        for sy in (-1, 1):
            x0, x1, y0, y1 = poste_rect(sx, sy)
            libres &= ~((r.xs[:, None] > x0 - 0.4) & (r.xs[:, None] < x1 + 0.4) & (r.ys[None, :] > y0 - 0.4) & (r.ys[None, :] < y1 + 0.4))
    p = MODULOS["potenciometro"]                                   # ni sobre el cuerpo del potenciometro (+0,4 mm de holgura)
    libres &= ~((r.xs[:, None] > CTRL_X - p["w"] / 2 - 0.4) & (r.xs[:, None] < CTRL_X + p["w"] / 2 + 0.4) &
                (r.ys[None, :] > SLOT_Y - p["h"] / 2 - 0.4) & (r.ys[None, :] < SLOT_Y + p["h"] / 2 + 0.4))
    r.extruir(anillo & libres, Z["borde"] - 0.8, Z["borde"])
    # ventana del OLED
    r.caja(OLED_CX - VENTANA / 2, OLED_CX + VENTANA / 2, -VENTANA / 2, VENTANA / 2, Z["borde"] - 0.2, Z["tapa1"] + PZ, False)
    # pulsadores: agujero y dos paredes que sujetan el cuerpo del pulsador
    for by in BTN_Y:
        r.caja(CTRL_X - BOTON_AGUJERO / 2, CTRL_X + BOTON_AGUJERO / 2, by - BOTON_AGUJERO / 2, by + BOTON_AGUJERO / 2,
               Z["borde"] - 0.2, Z["tapa1"] + PZ, False)
        for sy in (-1, 1):
            yy = by + sy * (BOTON_CUERPO / 2 + 0.15)
            r.caja(CTRL_X - BOTON_CUERPO / 2, CTRL_X + BOTON_CUERPO / 2, min(yy, yy + sy * 1.0), max(yy, yy + sy * 1.0),
                   Z["borde"] - 3.6, Z["borde"])
        # (el agujero se vuelve a abrir por si una pared lo ha tapado)
        r.caja(CTRL_X - BOTON_AGUJERO / 2, CTRL_X + BOTON_AGUJERO / 2, by - BOTON_AGUJERO / 2, by + BOTON_AGUJERO / 2,
               Z["borde"] - 3.8, Z["tapa1"] + PZ, False)
    # ranura del potenciometro
    r.caja(CTRL_X - RANURA[0] / 2, CTRL_X + RANURA[0] / 2, SLOT_Y - RANURA[1] / 2, SLOT_Y + RANURA[1] / 2,
           Z["borde"] - 0.2, Z["tapa1"] + PZ, False)
    # sujecion lateral del OLED: dos lengüetas a los lados del hueco
    r.caja(OLED_X0 - 1.2, OLED_X0, -3.0, 3.0, Z["oled0"] + 0.2, Z["borde"])
    r.caja(OLED_X1, OLED_X1 + 1.2, -3.0, 3.0, Z["oled0"] + 0.2, Z["borde"])
    # agujeros de los tornillos (pasantes, con avellanado)
    for sx in (-1, 1):
        for sy in (-1, 1):
            x0, x1, y0, y1 = poste_rect(sx, sy)
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            r.cilindro("z", cx, cy, 1.2, Z["borde"] - 1.0, Z["tapa1"] + PZ, False)
            # avellanado conico (embudo de 2,0 a 1,3 mm de radio a traves de toda la piel): la tapa se imprime boca abajo y
            # cada capa solo vuela 0,1 mm sobre la anterior (el limite sin soporte son 0,2 mm = 45 grados), asi que
            # no hace falta ningun soporte dentro del agujero. La cabeza del M2 se asienta en el cono.
            for k in range(8):
                r.cilindro("z", cx, cy, 2.0 - 0.1 * k, Z["tapa1"] - PZ * (k + 1), Z["tapa1"] + (PZ if k == 0 else -PZ * k), False)
    return r


# ----------------------------------------------------------------------------------------------------------------------
#  Voxeles -> malla (caras fusionadas) -> STL
# ----------------------------------------------------------------------------------------------------------------------
def _rectangulos(mask):
    """Fusiona en rectangulos una mascara 2D (u, v). Devuelve [(u0, u1, v0, v1)] en indices (u1/v1 exclusivos)."""
    rects = []
    abiertos = {}
    nu, nv = mask.shape
    hay = mask.any(axis=1)
    for u in range(nu + 1):
        if not abiertos and (u == nu or not hay[u]):
            continue
        fila = mask[u] if u < nu else np.zeros(nv, bool)
        d = np.diff(np.concatenate(([0], fila.astype(np.int8), [0])))
        ini = np.nonzero(d == 1)[0]
        fin = np.nonzero(d == -1)[0]
        actuales = set(zip(ini.tolist(), fin.tolist()))
        for clave in list(abiertos):
            if clave not in actuales:
                rects.append((abiertos.pop(clave), u, clave[0], clave[1]))
        for clave in actuales:
            if clave not in abiertos:
                abiertos[clave] = u
    return rects


def _conformar(quads):
    """Triangula las caras sin T-junctions: cada cara se subdivide con los vertices de otras caras que caen sobre sus bordes.
    (Las caras fusionadas tienen aristas largas pegadas a aristas partidas; sin esto la malla tiene aristas abiertas.)"""
    import bisect
    clave = lambda p: tuple(int(round(c * 2000)) for c in p)
    lineas = {}
    for q in quads:
        for p in q:
            k = clave(p)
            for ax in range(3):
                lk = (ax,) + tuple(k[i] for i in range(3) if i != ax)
                lineas.setdefault(lk, set()).add(k[ax])
    lineas = {k: sorted(v) for k, v in lineas.items()}
    tris = []
    for q in quads:
        pts = []
        extra = 0
        for i in range(4):
            a, b = q[i], q[(i + 1) % 4]
            ka, kb = clave(a), clave(b)
            ax = [j for j in range(3) if ka[j] != kb[j]][0]
            lk = (ax,) + tuple(ka[j] for j in range(3) if j != ax)
            lst = lineas[lk]
            lo, hi = sorted((ka[ax], kb[ax]))
            medios = lst[bisect.bisect_right(lst, lo):bisect.bisect_left(lst, hi)]
            if ka[ax] > kb[ax]:
                medios = medios[::-1]
            pts.append(a)
            for m in medios:
                pt = np.array(a, dtype=float)
                pt[ax] = m / 2000.0
                pts.append(pt)
                extra += 1
        if extra == 0:
            tris.append([q[0], q[1], q[2]])
            tris.append([q[0], q[2], q[3]])
        else:
            c = np.mean(q, axis=0)
            for i in range(len(pts)):
                tris.append([c, pts[i], pts[(i + 1) % len(pts)]])
    return np.array(tris, dtype=float)


def malla(r, dx=0.0, dy=0.0, dz=0.0, volteo_z=None):
    """Lista de triangulos (N,3,3) con las normales hacia fuera."""
    V = r.V
    Vp = np.pad(V, 1)
    tam = (PX, PX, PZ)
    org = (r.x0, r.y0, 0.0)
    quads = []
    for a in range(3):
        for s in (1, -1):
            sl = [slice(1, -1)] * 3
            sl[a] = slice(2, None) if s > 0 else slice(0, -2)
            F = V & ~Vp[tuple(sl)]
            u_ax, v_ax = [i for i in range(3) if i != a]
            for k in range(V.shape[a]):
                m = np.take(F, k, axis=a)
                if not m.any():
                    continue
                plano = org[a] + (k + (1 if s > 0 else 0)) * tam[a]
                for (u0, u1, v0, v1) in _rectangulos(m):
                    p = np.zeros((4, 3))
                    for i, (uu, vv) in enumerate(((u0, v0), (u1, v0), (u1, v1), (u0, v1))):
                        p[i, a] = plano
                        p[i, u_ax] = org[u_ax] + uu * tam[u_ax]
                        p[i, v_ax] = org[v_ax] + vv * tam[v_ax]
                    n = np.cross(p[1] - p[0], p[2] - p[0])
                    if n[a] * s < 0:
                        p = p[::-1]
                    quads.append(p)
    t = _conformar(quads)
    if volteo_z is not None:                     # voltear en Z (espejo) para imprimir la tapa con la cara exterior en la cama
        t[:, :, 2] = volteo_z - t[:, :, 2]
        t = t[:, ::-1, :]
    t[:, :, 0] += dx
    t[:, :, 1] += dy
    t[:, :, 2] += dz
    return t


def escribir_stl(ruta, tris, nombre):
    n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    l = np.linalg.norm(n, axis=1, keepdims=True)
    l[l == 0] = 1
    n = (n / l).astype("<f4")
    dt = np.dtype([("n", "<3f4"), ("v", "<9f4"), ("a", "<u2")])
    a = np.zeros(len(tris), dt)
    a["n"] = n
    a["v"] = tris.reshape(-1, 9).astype("<f4")
    with open(ruta, "wb") as f:
        f.write(nombre.encode("ascii", "replace")[:80].ljust(80, b" "))
        f.write(struct.pack("<I", len(tris)))
        f.write(a.tobytes())


# ----------------------------------------------------------------------------------------------------------------------
#  Vista previa (PNG): despiece isometrico, tapa vista de frente y corte lateral con los modulos
# ----------------------------------------------------------------------------------------------------------------------
def _fuente(tam):
    for nombre in ("DejaVuSans.ttf", "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf"):
        try:
            return ImageFont.truetype(nombre, tam)
        except OSError:
            pass
    return ImageFont.load_default()


def render_iso(tris_list, colores, ancho, alto, az=-38, el=28, escala=None, fondo=(246, 247, 249)):
    ss = 2
    img = Image.new("RGB", (ancho * ss, alto * ss), fondo)
    dr = ImageDraw.Draw(img)
    ca, sa = math.cos(math.radians(az)), math.sin(math.radians(az))
    ce, se = math.cos(math.radians(el)), math.sin(math.radians(el))

    def proy(p):
        x = p[..., 0] * ca - p[..., 1] * sa
        y = p[..., 0] * sa + p[..., 1] * ca
        z = p[..., 2]
        sx = x
        sy = -(z * ce + y * se)
        prof = y * ce - z * se
        return sx, sy, prof

    todos = np.concatenate(tris_list)
    sx, sy, _ = proy(todos)
    esc = escala or min(ancho * ss * 0.9 / (sx.max() - sx.min()), alto * ss * 0.9 / (sy.max() - sy.min()))
    ox = ancho * ss / 2 - esc * (sx.max() + sx.min()) / 2
    oy = alto * ss / 2 - esc * (sy.max() + sy.min()) / 2
    luz = np.array([-0.45, -0.55, 0.70])
    luz /= np.linalg.norm(luz)
    items = []
    for tris, col in zip(tris_list, colores):
        n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        l = np.linalg.norm(n, axis=1, keepdims=True)
        l[l == 0] = 1
        n = n / l
        d = np.clip(n @ luz, 0, 1)
        sxx, syy, prof = proy(tris)
        items.append((prof.mean(1), sxx, syy, d, np.full(len(tris), len(items)), n))
    prof = np.concatenate([i[0] for i in items])
    sxx = np.concatenate([i[1] for i in items])
    syy = np.concatenate([i[2] for i in items])
    dd = np.concatenate([i[3] for i in items])
    idc = np.concatenate([i[4] for i in items]).astype(int)
    nn = np.concatenate([i[5] for i in items])
    # normal hacia la camara: la camara mira desde -y (tras girar); cara visible si su normal proyectada en profundidad < 0
    ny = nn[:, 0] * sa + nn[:, 1] * ca
    nprof = ny * ce - nn[:, 2] * se
    visible = nprof < 0.02
    orden = np.argsort(-prof)
    for i in orden:
        if not visible[i]:
            continue
        base = colores[idc[i]]
        k = 0.45 + 0.55 * dd[i]
        c = tuple(int(min(255, b * k)) for b in base)
        poli = [(sxx[i][j] * esc + ox, syy[i][j] * esc + oy) for j in range(3)]
        dr.polygon(poli, fill=c)
    return img.resize((ancho, alto), Image.LANCZOS)


def _plano(dr, ox, oy, esc, titulo, rects, extras, f_s, f_p):
    """Vista en planta de una capa: contorno de la funda, postes, piezas fijas y los modulos de esa capa."""
    dr.text((ox, oy - 26), titulo, fill=(60, 60, 60), font=f_s)

    def P(x, y):
        return (ox + (x + OX / 2) * esc, oy + (OY / 2 - y) * esc)

    dr.rounded_rectangle([P(-OX / 2, OY / 2), P(OX / 2, -OY / 2)], radius=3 * esc, outline=(70, 120, 190), width=2)
    dr.rectangle([P(-HX, HY), P(HX, -HY)], outline=(170, 180, 200))
    for sx in (-1, 1):
        for sy in (-1, 1):
            x0, x1, y0, y1 = poste_rect(sx, sy)
            dr.rectangle([P(x0, y1), P(x1, y0)], fill=(205, 212, 224), outline=(120, 130, 150))
    for nombre, x0, x1, y0, y1, col in extras:
        dr.rectangle([P(x0, y1), P(x1, y0)], fill=col, outline=(150, 150, 150))
    for nombre, x0, x1, y0, y1, col in rects:
        dr.rectangle([P(x0, y1), P(x1, y0)], fill=col, outline=(30, 30, 30), width=2)
        tx, ty = P((x0 + x1) / 2, (y0 + y1) / 2)
        w = dr.textlength(nombre, font=f_p)
        dr.text((tx - w / 2, ty - 8), nombre, fill=(20, 20, 20), font=f_p)


def vista_previa(ruta, base, tapa, bandeja, tb, tt, tbd):
    W, H = 1500, 1560
    lienzo = Image.new("RGB", (W, H), (255, 255, 255))
    dr = ImageDraw.Draw(lienzo)
    f_t, f_s, f_p = _fuente(26), _fuente(17), _fuente(14)
    dr.text((30, 18), "Funda compacta  %.1f x %.1f x %.1f mm  (toda la electronica dentro)" % (OX, OY, Z["tapa1"]),
            fill=(20, 20, 20), font=f_t)

    # 1) despiece isometrico: base, bandeja y tapa
    sube_b = np.array([0.0, 0.0, 10.0])
    sube_t = np.array([0.0, 0.0, 26.0])
    iso = render_iso([tb, tbd + sube_b, tt + sube_t], [(70, 120, 190), (120, 170, 120), (215, 220, 228)], 900, 640)
    lienzo.paste(iso, (10, 50))
    dr.text((30, 690), "Despiece: base (azul), bandeja con el NodeMCU (verde) y tapa", fill=(60, 60, 60), font=f_s)

    # 2) tapa de frente
    fr = render_iso([tt], [(215, 220, 228)], 560, 470, az=0, el=89.9)
    lienzo.paste(fr, (930, 55))
    dr.text((1010, 520), "Tapa vista de frente", fill=(60, 60, 60), font=f_s)

    # 3) plantas de las tres capas
    esc = 7.6
    m = MODULOS
    y_plano = 770
    fondo = [
        ("bateria", BAT_X0, BAT_X1, BAT_Y0, BAT_Y1, (255, 196, 120)),
        ("LoRa", LORA_X0, LORA_X1, LORA_Y0, LORA_Y1, (160, 220, 150)),
        ("cargador", CAR_X0, CAR_X1, CAR_Y0, CAR_Y1, (150, 200, 240)),
    ]
    col = [(c[0], c[1], c[2], c[3], c[4], (225, 225, 225)) for c in [("col", x0, x1, y0, y1, 0) for x0, x1, y0, y1 in COLUMNAS]]
    _plano(dr, 40, y_plano, esc, "Capa del fondo (planta)", fondo, [("", c[1], c[2], c[3], c[4], (225, 225, 225)) for c in col], f_s, f_p)
    medio = [
        ("NodeMCU", MCU_X0, MCU_X1, -m["mcu"]["h"] / 2, m["mcu"]["h"] / 2, (240, 150, 150)),
        ("antena interna", ANT_X0, ANT_X1, ANT_Y0, ANT_Y1, (255, 235, 140)),
        ("int.", SW_X0, SW_X1, SW_Y - m["interruptor"]["w"] / 2, SW_Y + m["interruptor"]["w"] / 2, (210, 190, 240)),
    ]
    ven = [("", x0, x1, y0, y1, (235, 235, 235)) for x0, x1, y0, y1 in VENTANAS]
    _plano(dr, 40 + OX * esc + 40, y_plano, esc, "Capa media sobre la bandeja (planta)", medio, ven, f_s, f_p)
    cara = [
        ("OLED", OLED_X0 + HOLG, OLED_X1 - HOLG, -m["oled"]["h"] / 2, m["oled"]["h"] / 2, (190, 170, 235)),
        ("A", CTRL_X - BOTON_CUERPO / 2, CTRL_X + BOTON_CUERPO / 2, BTN_Y[0] - 3, BTN_Y[0] + 3, (250, 200, 160)),
        ("B", CTRL_X - BOTON_CUERPO / 2, CTRL_X + BOTON_CUERPO / 2, BTN_Y[1] - 3, BTN_Y[1] + 3, (250, 200, 160)),
        ("", CTRL_X - RANURA[0] / 2, CTRL_X + RANURA[0] / 2, SLOT_Y - RANURA[1] / 2, SLOT_Y + RANURA[1] / 2, (160, 160, 160)),
    ]
    _plano(dr, 40 + 2 * (OX * esc + 40), y_plano, esc, "Capa de la cara (planta)", cara, [], f_s, f_p)

    # 4) corte longitudinal (plano y = 0)
    esc2 = 12.0
    x0p, y0p = 60, 1190
    ancho_px = int(OX * esc2)
    zmax = Z["tapa1"]
    dr.text((30, 1130), "Corte longitudinal por y = 0 (la antena, el LoRa y el interruptor quedan fuera de este plano: ver plantas)",
            fill=(60, 60, 60), font=f_s)

    def rect(xa, xb, za, zb, col, outline=None):
        dr.rectangle([x0p + (xa + OX / 2) * esc2, y0p + (zmax - zb) * esc2, x0p + (xb + OX / 2) * esc2, y0p + (zmax - za) * esc2],
                     fill=col, outline=outline)

    for pieza, color in ((base, (70, 120, 190)), (bandeja, (120, 170, 120)), (tapa, (150, 160, 175))):
        iy = int(round((0 - pieza.y0) / PX))
        corte = pieza.V[:, iy, :]
        for ix in range(corte.shape[0]):
            zs = np.nonzero(corte[ix])[0]
            if len(zs) == 0:
                continue
            xa = pieza.x0 + ix * PX
            ini = zs[0]
            prev = zs[0]
            for zz in list(zs[1:]) + [None]:
                if zz is None or zz != prev + 1:
                    rect(xa, xa + PX, ini * PZ, (prev + 1) * PZ, color)
                    if zz is not None:
                        ini = zz
                if zz is not None:
                    prev = zz
    for nombre, xa, xb, ya, yb, za, zb in cajas_modulos():
        if nombre in ("bateria", "cargador", "NodeMCU", "OLED") and ya < 0 < yb:
            colm = {"bateria": (255, 196, 120), "cargador": (150, 200, 240), "NodeMCU": (240, 150, 150), "OLED": (190, 170, 235)}[nombre]
            rect(xa, xb, za, zb, colm, outline=(40, 40, 40))
            dr.text((x0p + ((xa + xb) / 2 + OX / 2) * esc2 - 6 * len(nombre) / 2 * 1.3, y0p + (zmax - (za + zb) / 2) * esc2 - 8),
                    nombre, fill=(20, 20, 20), font=f_p)
    dr.line([x0p + ancho_px + 14, y0p, x0p + ancho_px + 14, y0p + zmax * esc2], fill=(90, 90, 90), width=1)
    dr.text((x0p + ancho_px + 22, y0p + zmax * esc2 / 2 - 8), "%.1f mm" % zmax, fill=(40, 40, 40), font=f_s)
    dr.line([x0p, y0p + zmax * esc2 + 14, x0p + ancho_px, y0p + zmax * esc2 + 14], fill=(90, 90, 90), width=1)
    dr.text((x0p + ancho_px / 2 - 30, y0p + zmax * esc2 + 18), "%.1f mm" % OX, fill=(40, 40, 40), font=f_s)

    # comparativa con la funda original
    vol_old = 100 * 40 * 29
    vol_new = OX * OY * Z["tapa1"]
    texto = ["Original: 100 x 40 x 29 mm = %.0f cm3" % (vol_old / 1000),
             "Compacta: %.1f x %.1f x %.1f mm = %.0f cm3" % (OX, OY, Z["tapa1"], vol_new / 1000),
             "Volumen  -%.0f %%   Huella  -%.0f %%   Grosor  -%.0f %%" % (
                 100 * (1 - vol_new / vol_old), 100 * (1 - OX * OY / (100 * 40)), 100 * (1 - Z["tapa1"] / 29))]
    for i, t in enumerate(texto):
        dr.text((930, 1180 + i * 28), t, fill=(30, 30, 30), font=f_s)
    lienzo.save(ruta)


# ----------------------------------------------------------------------------------------------------------------------
def cajas_modulos():
    """Volumen que ocupa cada modulo dentro de la funda: (nombre, x0, x1, y0, y1, z0, z1)."""
    m = MODULOS
    cajas = [
        ("bateria", BAT_X0, BAT_X1, BAT_Y0, BAT_Y1, Z["bat0"], Z["bat0"] + m["bateria"]["t"]),
        ("LoRa", LORA_X0, LORA_X1, LORA_Y0, LORA_Y1, Z["bat0"], Z["bat0"] + m["lora"]["t"]),
        ("cargador", CAR_X0, CAR_X1, CAR_Y0, CAR_Y1, Z["bat0"], Z["bat0"] + m["cargador"]["t"]),
        ("NodeMCU", MCU_X0, MCU_X1, -m["mcu"]["h"] / 2, m["mcu"]["h"] / 2, Z["mcu0"], Z["mcu1"]),
        ("OLED", OLED_X0 + HOLG, OLED_X1 - HOLG, -m["oled"]["h"] / 2, m["oled"]["h"] / 2, Z["oled0"], Z["oled1"]),
        ("antena interna", ANT_X0, ANT_X1, ANT_Y0, ANT_Y1, Z["mcu0"], Z["mcu0"] + ANTENA["t"]),
        ("interruptor", SW_X0, SW_X1, SW_Y - m["interruptor"]["w"] / 2, SW_Y + m["interruptor"]["w"] / 2,
         Z["mcu0"], Z["mcu0"] + m["interruptor"]["t"]),
    ]
    for i, by in enumerate(BTN_Y):
        cajas.append(("pulsador %s" % "AB"[i], CTRL_X - BOTON_CUERPO / 2, CTRL_X + BOTON_CUERPO / 2,
                      by - BOTON_CUERPO / 2, by + BOTON_CUERPO / 2, Z["borde"] - 3.5, Z["borde"]))
    p = m["potenciometro"]
    cajas.append(("potenciometro", CTRL_X - p["w"] / 2, CTRL_X + p["w"] / 2, SLOT_Y - p["h"] / 2, SLOT_Y + p["h"] / 2,
                  Z["borde"] - p["t"], Z["borde"]))
    return cajas


def solape(a, b):
    n = min(a.V.shape[2], b.V.shape[2])
    return int((a.V[:, :, :n] & b.V[:, :, :n]).sum())


def verificar(base, tapa, bandeja):
    """Comprueba que ningun modulo choca con la funda ni con otro modulo y que las tres piezas encajan sin pisarse."""
    problemas = 0
    cajas = cajas_modulos()
    for nombre, x0, x1, y0, y1, z0, z1 in cajas:
        for pieza, r in (("base", base), ("tapa", tapa), ("bandeja", bandeja)):
            a, b = r._sl(x0, x1, r.x0, r.nx, PX)
            c, d = r._sl(y0, y1, r.y0, r.ny, PX)
            e, f = r._sl(z0 + 0.01, z1 - 0.01, 0.0, r.nz, PZ)
            n = int(r.V[a + 1:b - 1, c + 1:d - 1, e:f].sum())
            if n:
                print("  CHOQUE: %s con la %s (%.2f mm3)" % (nombre, pieza, n * PX * PX * PZ))
                problemas += 1
    for i in range(len(cajas)):
        for j in range(i + 1, len(cajas)):
            A, B = cajas[i], cajas[j]
            if all(min(A[2 * k + 2], B[2 * k + 2]) - max(A[2 * k + 1], B[2 * k + 1]) > 0.05 for k in range(3)):
                print("  CHOQUE entre modulos: %s y %s" % (A[0], B[0]))
                problemas += 1
    for na, a, nb, b in (("base", base, "bandeja", bandeja), ("base", base, "tapa", tapa), ("bandeja", bandeja, "tapa", tapa)):
        n = solape(a, b)
        if n:
            print("  CHOQUE entre piezas: %s y %s (%.2f mm3)" % (na, nb, n * PX * PX * PZ))
            problemas += 1
    # todo modulo dentro del interior
    for nombre, x0, x1, y0, y1, z0, z1 in cajas:
        if x0 < -HX - 0.01 or x1 > HX + 0.01 or y0 < -HY - 0.01 or y1 > HY + 0.01 or z1 > Z["borde"]:
            print("  FUERA de la funda: %s" % nombre)
            problemas += 1
    return problemas


def comprobar_malla(tris):
    """Aristas abiertas, aristas repetidas y triangulos degenerados de una malla (todo debe ser 0)."""
    from collections import Counter
    v = np.round(tris.reshape(-1, 3), 3)
    _, inv = np.unique(v, axis=0, return_inverse=True)
    idx = inv.reshape(-1, 3)
    aristas = np.concatenate([idx[:, [0, 1]], idx[:, [1, 2]], idx[:, [2, 0]]])
    c = Counter(map(tuple, aristas.tolist()))
    abiertas = sum(1 for (a, b), n in c.items() if c.get((b, a), 0) != n)
    repetidas = sum(1 for n in c.values() if n > 1)
    area = np.linalg.norm(np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0]), axis=1)
    return abiertas, repetidas, int((area < 1e-9).sum())


# ----------------------------------------------------------------------------------------------------------------------
def resumen():
    vol_old = 100 * 40 * 29
    vol_new = OX * OY * Z["tapa1"]
    lineas = [
        "Funda compacta: exterior %.1f x %.1f x %.1f mm (original 100 x 40 x 29)" % (OX, OY, Z["tapa1"]),
        "  volumen %.0f cm3 (-%.0f %%), huella -%.0f %%, grosor -%.0f %%" % (
            vol_new / 1000, 100 * (1 - vol_new / vol_old), 100 * (1 - OX * OY / 4000), 100 * (1 - Z["tapa1"] / 29)),
        "  interior %.1f x %.1f mm; capas (z): fondo %.1f-%.1f, bandeja %.1f-%.1f, NodeMCU %.1f-%.1f, OLED %.1f-%.1f, tapa %.1f-%.1f" % (
            IX, IY, Z["bat0"], Z["bat1"], Z["band0"], Z["mcu0"], Z["mcu0"], Z["mcu1"], Z["oled0"], Z["oled1"], Z["borde"], Z["tapa1"]),
        "  ventana OLED %.1f x %.1f en x=%.1f; pulsadores en x=%.1f, y=%s; ranura %.1f x %.1f en y=%.1f" % (
            VENTANA, VENTANA, OLED_CX, CTRL_X, BTN_Y, RANURA[0], RANURA[1], SLOT_Y),
        "  USB cargador en y=%.1f (z %.1f-%.1f); USB NodeMCU en y=0 (z %.1f-%.1f); aberturas %.1f x %.1f mm; palanca del interruptor en la pared izquierda" % (
            CAR_YC, Z_USB_CARGADOR - USB_H / 2, Z_USB_CARGADOR + USB_H / 2, Z_USB_MCU - USB_H / 2, Z_USB_MCU + USB_H / 2, USB_W, USB_H),
    ]
    return "\n".join(lineas)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--medidas", action="store_true", help="solo escribe el resumen de medidas")
    ap.add_argument("--salida", default=HERE, help="carpeta de salida")
    args = ap.parse_args()
    print(resumen())
    if args.medidas:
        return 0
    base = crear_base()
    tapa = crear_tapa()
    bandeja = crear_bandeja()
    problemas = verificar(base, tapa, bandeja)
    print("  interferencias modulos/piezas: %s" % ("ninguna" if problemas == 0 else "%d (revisa las medidas)" % problemas))
    tb = malla(base)
    tt = malla(tapa)
    tbd = malla(bandeja)
    sx, sy = OX + 6.0, OY + 6.0                                          # placa de 2 x 2 (123 x 97 mm: cabe en camas de 180 mm)
    tt_imp = malla(tapa, volteo_z=Z["tapa1"], dx=sx / 2, dy=-sy)         # tapa boca abajo, debajo de las otras dos
    tbd_imp = malla(bandeja, dx=sx, dz=-Z["band0"])                       # bandeja plana, al lado de la base
    tb_imp = malla(base, dx=0.0)
    malos = 0
    for nombre, t in (("base", tb), ("bandeja", tbd), ("tapa", tt)):
        ab, rep_, deg = comprobar_malla(t)
        print("  malla %s: %d triangulos, aristas abiertas %d, repetidas %d, degenerados %d" % (nombre, len(t), ab, rep_, deg))
        malos += ab + rep_ + deg
    problemas += malos
    escribir_stl(os.path.join(args.salida, "FundaCompacta_Base.stl"), tb, "Funda compacta - base")
    escribir_stl(os.path.join(args.salida, "FundaCompacta_Bandeja.stl"), malla(bandeja, dz=-Z["band0"]), "Funda compacta - bandeja (plana)")
    escribir_stl(os.path.join(args.salida, "FundaCompacta_Tapa.stl"), malla(tapa, volteo_z=Z["tapa1"]), "Funda compacta - tapa (boca abajo)")
    escribir_stl(os.path.join(args.salida, "FundaCompacta_PlacaImpresion.stl"), np.concatenate([tb_imp, tbd_imp, tt_imp]),
                 "Funda compacta - placa de impresion")
    escribir_stl(os.path.join(args.salida, "FundaCompacta_Montada.stl"), np.concatenate([tb, tbd, tt]), "Funda compacta - montada")
    vista_previa(os.path.join(args.salida, "FundaCompactaPreview.png"), base, tapa, bandeja, tb, tt, tbd)
    for nombre in ("Base", "Bandeja", "Tapa", "PlacaImpresion", "Montada"):
        p = os.path.join(args.salida, "FundaCompacta_%s.stl" % nombre)
        print("  %s  %.1f MB" % (os.path.basename(p), os.path.getsize(p) / 1e6))
    return 1 if problemas else 0


if __name__ == "__main__":
    sys.exit(main())
