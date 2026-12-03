#!/usr/bin/env python3
"""Generador de los iconos del menu (src/Icons.cpp).

Cada icono es una "pegatina": silueta rellena con el detalle interior en negro, como los dibujos del hipopotamo.
Solo necesita la libreria estandar; con --vista <png> (y Pillow) deja una hoja de contacto ampliada.

  python3 tools/gen_icons.py                      # reescribe src/Icons.cpp
  python3 tools/gen_icons.py --vista /tmp/ic.png   # ademas, hoja de contacto

Formato de salida = el de Adafruit_GFX::drawBitmap (filas de ceil(w/8) bytes, bit 7 = pixel de la izquierda, 1 = encendido).
"""
import argparse
import math
import os


class Lienzo:
    def __init__(self, w, h):
        self.w, self.h = w, h
        self.p = [[0] * w for _ in range(h)]

    # --- primitivas -------------------------------------------------------------------------------------------------
    def px(self, x, y, v=1):
        if 0 <= x < self.w and 0 <= y < self.h:
            self.p[y][x] = v

    def pts(self, lista, v=1):
        for x, y in lista:
            self.px(x, y, v)

    def rect(self, x0, y0, x1, y1, v=1):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                self.px(x, y, v)

    def marco(self, x0, y0, x1, y1, v=1):
        for x in range(x0, x1 + 1):
            self.px(x, y0, v); self.px(x, y1, v)
        for y in range(y0, y1 + 1):
            self.px(x0, y, v); self.px(x1, y, v)

    def rrect(self, x0, y0, x1, y1, r, v=1):
        for y in range(y0, y1 + 1):
            for x in range(x0, x1 + 1):
                dx = max(x0 + r - x, 0, x - (x1 - r))
                dy = max(y0 + r - y, 0, y - (y1 - r))
                if dx * dx + dy * dy <= r * r + r * 0.6:
                    self.px(x, y, v)

    def disco(self, cx, cy, r, v=1):
        for y in range(self.h):
            for x in range(self.w):
                if (x - cx) ** 2 + (y - cy) ** 2 <= r * r:
                    self.px(x, y, v)

    def elipse(self, cx, cy, rx, ry, v=1):
        for y in range(self.h):
            for x in range(self.w):
                if ((x - cx) / rx) ** 2 + ((y - cy) / ry) ** 2 <= 1.0:
                    self.px(x, y, v)

    def anillo(self, cx, cy, r0, r1, v=1):
        for y in range(self.h):
            for x in range(self.w):
                d = (x - cx) ** 2 + (y - cy) ** 2
                if r0 * r0 <= d <= r1 * r1:
                    self.px(x, y, v)

    def linea(self, x0, y0, x1, y1, v=1, grosor=1):
        n = max(abs(x1 - x0), abs(y1 - y0), 1)
        for i in range(n + 1):
            x = round(x0 + (x1 - x0) * i / n)
            y = round(y0 + (y1 - y0) * i / n)
            if grosor == 1:
                self.px(x, y, v)
            else:
                self.rect(x, y, x + grosor - 1, y + grosor - 1, v)

    def poli(self, puntos, v=1):
        ys = [p[1] for p in puntos]
        for y in range(min(ys), max(ys) + 1):
            xs = []
            for i in range(len(puntos)):
                (xa, ya), (xb, yb) = puntos[i], puntos[(i + 1) % len(puntos)]
                if ya == yb:
                    continue
                if min(ya, yb) <= y < max(ya, yb) or y == max(ya, yb) == max(ys):
                    xs.append(xa + (xb - xa) * (y - ya) / (yb - ya))
            xs.sort()
            for i in range(0, len(xs) - 1, 2):
                for x in range(math.ceil(xs[i] - 0.5), math.floor(xs[i + 1] + 0.5) + 1):
                    self.px(x, y, v)

    def arte(self, x0, y0, filas, v=1):
        """Estampa texto: '#' enciende (v=1) o apaga (v=0), cualquier otro caracter no toca."""
        for j, fila in enumerate(filas):
            for i, c in enumerate(fila):
                if c == '#':
                    self.px(x0 + i, y0 + j, v)

    def espejo(self):
        """Simetriza la mitad izquierda sobre la derecha (OR)."""
        for y in range(self.h):
            for x in range(self.w // 2):
                if self.p[y][x]:
                    self.p[y][self.w - 1 - x] = 1

    def bytes(self):
        stride = (self.w + 7) // 8
        out = []
        for y in range(self.h):
            for b in range(stride):
                byte = 0
                for i in range(8):
                    x = b * 8 + i
                    if x < self.w and self.p[y][x]:
                        byte |= 0x80 >> i
                out.append(byte)
        return out

    def ascii(self):
        return "\n".join("".join("#" if c else "." for c in f) for f in self.p)


# ======================================================================================================================
#  ICONOS 22x22 (cuadricula de Instant y de Juegos)
# ======================================================================================================================
S = 22

def cara(c, cx=10.5, cy=10.5, r=10.4):
    c.disco(cx, cy, r)


def icono_feliz():
    c = Lienzo(S, S)
    cara(c)
    # ojos de alegria "^ ^"
    c.pts([(4, 9), (5, 8), (6, 7), (7, 7), (8, 8), (9, 9)], 0)
    c.pts([(12, 9), (13, 8), (14, 7), (15, 7), (16, 8), (17, 9)], 0)
    # boca abierta con lengua
    c.arte(5, 12, ["############",
                   ".##########.",
                   "..########..",
                   "...######...",
                   "....####...."], 0)
    c.arte(8, 16, ["######"], 1)
    c.arte(9, 15, ["####"], 1)
    # mofletes
    c.pts([(2, 12), (3, 12), (2, 13), (18, 12), (19, 12), (19, 13)], 0)
    return c


def icono_meh():
    c = Lienzo(S, S)
    cara(c)
    c.rect(4, 8, 8, 8, 0)             # parpados caidos...
    c.rect(13, 8, 17, 8, 0)
    c.rect(5, 9, 7, 11, 0)            # ...sobre los ojos
    c.rect(14, 9, 16, 11, 0)
    c.pts([(5, 10), (14, 10)], 1)     # brillo
    c.rect(6, 15, 15, 16, 0)          # boca plana, un poco torcida
    c.pts([(16, 14), (5, 16)], 0)
    return c


def icono_cansada():
    c = Lienzo(S, S)
    c.disco(8.5, 13.5, 8.4)
    # ojos cerrados "u u" y bostezo
    c.pts([(3, 12), (4, 13), (5, 13), (6, 13), (7, 12)], 0)
    c.pts([(10, 12), (11, 13), (12, 13), (13, 13), (14, 12)], 0)
    c.arte(6, 16, [".####.",
                   "######",
                   "######",
                   ".####."], 0)
    # Zzz
    c.arte(12, 0, ["#######",
                   "#######",
                   "....##.",
                   "...##..",
                   "..##...",
                   ".##....",
                   "#######",
                   "#######"], 1)
    c.arte(18, 9, ["####",
                   "..#.",
                   ".#..",
                   "####"], 1)
    return c


def icono_corazon():
    c = Lienzo(S, S)
    # corazon construido con dos discos y un triangulo (mas limpio que a mano)
    c.disco(6.2, 8.2, 5.6)
    c.disco(15.8, 8.2, 5.6)
    c.poli([(0, 10), (21, 10), (10.5, 20)], 1)
    c.rect(1, 9, 20, 10, 1)
    # brillo
    c.pts([(4, 5), (3, 6), (3, 7), (4, 8), (5, 4)], 0)
    # chispas
    c.arte(18, 0, [".#.", "###", ".#."], 1)
    c.arte(0, 17, [".#.", "###", ".#."], 1)
    return c


def icono_hambre():
    c = Lienzo(S, S)
    # pan de arriba (con semillas)
    c.arte(0, 1, [
        ".......########.......",
        "....##############....",
        "...################...",
        "..##################..",
        ".####################.",
        ".####################.",
        "######################",
        "######################",
    ], 1)
    c.pts([(6, 4), (11, 3), (15, 4), (9, 6), (13, 6), (4, 6), (17, 6)], 0)
    # lechuga ondulada
    c.arte(0, 11, [
        "######################",
        "#.###.###.###.###.###.#",
    ], 1)
    c.rect(0, 11, 21, 11, 1)
    c.pts([(x, 12) for x in range(22)], 0)
    for x in (0, 1, 2, 4, 5, 6, 8, 9, 10, 12, 13, 14, 16, 17, 18, 20, 21):
        c.px(x, 12, 1)
    # carne
    c.rrect(0, 14, 21, 17, 2, 1)
    # queso (pico a la izquierda)
    # pan de abajo
    c.rrect(1, 19, 20, 21, 2, 1)
    c.pts([(x, 18) for x in range(22)], 0)
    c.pts([(x, 13) for x in range(22)], 0)
    c.pts([(x, 10) for x in range(22)], 0)
    return c


def icono_mochila():
    c = Lienzo(S, S)
    # asa
    c.anillo(10.5, 3.5, 2.5, 4.4, 1)
    c.rect(0, 5, 21, 5, 0)
    # cuerpo
    c.rrect(2, 4, 19, 21, 6, 1)
    c.rrect(0, 12, 2, 19, 1, 1)       # bolsillos laterales
    c.rrect(19, 12, 21, 19, 1, 1)
    c.pts([(2, y) for y in range(12, 20)], 0)
    c.pts([(19, y) for y in range(12, 20)], 0)
    # solapa y cremallera
    c.linea(4, 10, 17, 10, 0)
    c.pts([(4, 9), (17, 9)], 0)
    c.arte(9, 11, ["##", "##"], 0)    # tirador
    # bolsillo delantero
    c.marco(5, 14, 16, 19, 0)
    c.linea(5, 16, 16, 16, 0)
    return c


def letra_z():
    return ["#########",
            "#########",
            ".......##",
            "......##.",
            ".....##..",
            "....##...",
            "...##....",
            "..##.....",
            "##.......",
            "#########",
            "#########"]


def letra_n():
    return ["###.....##",
            "####....##",
            "####....##",
            "##.##...##",
            "##..##..##",
            "##...##.##",
            "##....####",
            "##....####",
            "##.....###",
            "##......##",
            "##......##"]


def ficha_inicial(letra, adorno):
    c = Lienzo(S, S)
    c.disco(9.5, 12.5, 9.4)
    c.anillo(9.5, 12.5, 7.2, 7.9, 0)     # aro interior (como una medalla)
    filas = letra()
    ancho = len(filas[0])
    c.arte(round(9.5 - ancho / 2 + 0.5), 7, filas, 0)
    adorno(c)
    return c


def adorno_corazon(c):
    c.arte(15, 0, [".##.##.",
                   "#######",
                   "#######",
                   ".#####.",
                   "..###..",
                   "...#..."], 1)


def adorno_estrella(c):
    c.arte(15, 0, ["...#...",
                   "...#...",
                   "..###..",
                   "#######",
                   "..###..",
                   "...#...",
                   "...#..."], 1)


def icono_tetris():
    c = Lienzo(S, S)

    def solido(i, j):
        x, y = 1 + i * 5, 1 + j * 5
        c.rect(x, y, x + 3, y + 3, 1)

    def hueco(i, j):
        x, y = 1 + i * 5, 1 + j * 5
        c.marco(x, y, x + 3, y + 3, 1)

    # pieza T cayendo (solo contorno) y pila colocada (maciza)
    for i, j in ((1, 0), (0, 1), (1, 1), (2, 1)):
        hueco(i, j)
    for i, j in ((0, 2), (1, 2), (3, 2), (0, 3), (1, 3), (2, 3), (3, 3)):
        solido(i, j)
    solido(3, 1)
    return c


def icono_poker():
    c = Lienzo(S, S)
    # carta de atras (reverso punteado)
    c.rrect(0, 3, 12, 21, 2, 1)
    for y in range(6, 19):
        for x in range(3, 8):
            if (x + y) % 2 == 0:
                c.px(x, y, 0)
    # carta de delante, con un hueco negro alrededor para separarla
    c.rrect(6, 0, 20, 20, 3, 0)
    c.rrect(7, 1, 19, 19, 3, 1)
    c.arte(9, 3, [".#.", "#.#", "###", "#.#", "#.#"], 0)          # A
    c.arte(11, 9, ["...#...",
                   "..###..",
                   ".#####.",
                   "#######",
                   "#######",
                   "#######",
                   ".##.##.",
                   "...#...",
                   "..###.."], 0)
    return c


def icono_refill():
    c = Lienzo(S, S)
    # asa y jarra
    c.anillo(16.5, 14.5, 3.4, 5.4, 1)
    c.rrect(2, 8, 16, 21, 2, 1)
    c.disco(16.5, 14.5, 2.4, 0)
    c.pts([(15, y) for y in range(11, 19)], 1)
    # espuma desbordada (con un goteo por la izquierda)
    c.disco(4.5, 6.5, 3.6); c.disco(9, 4.2, 4.0); c.disco(13.6, 5.4, 3.6); c.disco(16.5, 8, 2.2)
    c.rect(1, 6, 3, 11, 1)
    c.pts([(x, 10) for x in range(5, 15)], 0)             # la espuma flota sobre la cerveza
    # burbujas y brillo
    c.pts([(6, 13), (6, 17), (9, 15), (12, 12), (12, 18), (9, 19), (13, 15)], 0)
    c.pts([(4, 12), (4, 13), (4, 14)], 0)
    return c


def icono_bola():
    c = Lienzo(S, S)
    c.disco(10.5, 10.5, 10.4)
    c.disco(10.5, 10.0, 5.6, 0)                               # ventana
    c.poli([(7, 8), (14, 8), (10.5, 14)], 1)                  # triangulo de la respuesta
    c.pts([(3, 6), (3, 5), (4, 4), (5, 3), (6, 3)], 0)        # brillo
    c.arte(8, 17, ["######"], 0)
    return c


def icono_radar():
    c = Lienzo(S, S)
    c.anillo(10.5, 10.5, 9.4, 10.5, 1)
    c.anillo(10.5, 10.5, 5.2, 6.1, 1)
    # abanico del barrido (punteado) entre -80 y -15 grados
    for y in range(S):
        for x in range(S):
            dx, dy = x - 10.5, y - 10.5
            d = math.hypot(dx, dy)
            if d < 9.2 and d > 1:
                a = math.degrees(math.atan2(-dy, dx))
                if 15 <= a <= 80 and (x + y) % 2 == 0 and d > 2:
                    c.px(x, y, 1)
    c.linea(10, 10, 18, 3, 1)
    c.disco(10.5, 10.5, 1.8, 1)
    c.arte(14, 11, ["##", "##"], 1)                            # eco
    c.arte(5, 15, ["##", "##"], 1)
    return c


def icono_raya():
    c = Lienzo(S, S)
    # tablero: dos lineas finas en cada sentido y simbolos macizos de 5x5 en las casillas (1..5, 9..13, 17..21)
    for a in (7, 15):
        c.rect(a, 0, a, 21, 1)
        c.rect(0, a, 21, a, 1)
    X = ["##.##", ".###.", "..#..", ".###.", "##.##"]
    O = [".###.", "##.##", "#...#", "##.##", ".###."]
    pos = (1, 9, 17)
    for (i, j, f) in ((0, 0, X), (2, 0, O), (1, 1, X), (2, 1, X), (0, 2, O), (2, 2, O)):
        c.arte(pos[i], pos[j], f, 1)
    return c


# ======================================================================================================================
#  ICONOS 40x30 (menu principal)
# ======================================================================================================================
def icono_enviar():
    c = Lienzo(40, 30)
    c.poli([(38, 2), (6, 13), (17, 17)], 1)                   # ala superior
    c.poli([(38, 2), (19, 19), (21, 27)], 1)                  # ala inferior / pliegue
    c.poli([(17, 18), (20, 21), (14, 26)], 1)                 # cola
    # lineas de velocidad
    c.linea(0, 20, 8, 20, 1)
    c.linea(2, 24, 11, 24, 1)
    c.linea(0, 16, 4, 16, 1)
    # pliegue en negro
    c.linea(17, 17, 36, 4, 0)
    return c


def icono_historial():
    c = Lienzo(40, 30)
    # globo de atras (solo contorno)
    c.rrect(17, 1, 38, 15, 4, 1)
    c.rrect(18, 2, 37, 14, 3, 0)
    c.poli([(33, 14), (33, 19), (28, 14)], 1)
    c.poli([(32, 13), (32, 16), (30, 13)], 0)
    c.linea(22, 6, 33, 6, 1)
    c.linea(22, 9, 29, 9, 1)
    # globo de delante (relleno)
    c.rrect(5, 11, 28, 25, 4, 0)
    c.rrect(2, 8, 25, 22, 4, 1)
    c.poli([(7, 22), (7, 28), (14, 22)], 1)
    for y, x1 in ((12, 21), (15, 18), (18, 14)):
        c.linea(6, y, x1, y, 0)
        c.linea(6, y + 1, x1, y + 1, 0)
    return c


def icono_mando():
    c = Lienzo(40, 30)
    # asas y cuerpo
    c.rrect(3, 7, 36, 20, 6, 1)
    c.disco(9.5, 19.5, 7.4); c.disco(30.5, 19.5, 7.4)
    # gatillos
    c.rrect(7, 3, 14, 7, 1, 1)
    c.rrect(25, 3, 32, 7, 1, 1)
    # cruceta
    c.rect(8, 13, 16, 15, 0)
    c.rect(11, 10, 13, 18, 0)
    # botones
    c.disco(27.5, 13.5, 2.2, 0)
    c.disco(32.5, 13.5, 2.2, 0)
    # select / start
    c.rect(17, 14, 19, 15, 0)
    c.rect(21, 14, 23, 15, 0)
    return c


def icono_zi():
    return ficha_inicial(letra_z, adorno_corazon)


def icono_nour():
    return ficha_inicial(letra_n, adorno_estrella)


# nombre C -> constructor
ICONOS = [
    ("iconoCaraFeliz", icono_feliz, "happy"),
    ("iconoCaraSeria", icono_meh, "meh"),
    ("iconoZZZ", icono_cansada, "cansada"),
    ("iconoCorazon", icono_corazon, "kissy"),
    ("iconoHambre", icono_hambre, "hambrienta"),
    ("iconoMochila", icono_mochila, "busy busy"),
    ("iconoZi", icono_zi, "Zi"),
    ("iconoNour", icono_nour, "Nour"),
    ("iconoTetris", icono_tetris, "Tetris"),
    ("iconoPoker", icono_poker, "Poker"),
    ("iconoRefill", icono_refill, "Refill"),
    ("iconoDado", icono_bola, "Choose4Me (bola magica)"),
    ("iconoRadar", icono_radar, "HippoRadar"),
    ("iconoCruz", icono_raya, "3 en raya"),
    ("flechaBitMap", icono_enviar, "Env (40x30)"),
    ("carpetaBitMap", icono_historial, "Hist (40x30)"),
    ("iconoMando", icono_mando, "Jueg (40x30)"),
]


def escribir_cpp(ruta):
    L = ["// GENERADO por tools/gen_icons.py: no editar a mano (cambia el generador y vuelve a ejecutarlo).",
         "// Iconos del menu: pegatinas rellenas con detalle interior en negro (mismo lenguaje que el hipopotamo).",
         "//   22x22: cuadricula de Instant y de Juegos.   40x30: iconos del menu principal.",
         '#include "Display.h"', ""]
    for nombre, f, desc in ICONOS:
        c = f()
        L.append("// %s  (%dx%d)" % (desc, c.w, c.h))
        L.append("const unsigned char %s[] PROGMEM = {" % nombre)
        b = c.bytes()
        stride = (c.w + 7) // 8
        for i in range(0, len(b), stride):
            L.append("  " + ", ".join("0x%02x" % v for v in b[i:i + stride]) + ",")
        L.append("};")
        L.append("")
    with open(ruta, "w", encoding="utf-8") as fh:
        fh.write("\n".join(L))


def vista(ruta, zoom=5):
    from PIL import Image
    ims = [f() for _, f, _ in ICONOS]
    W = sum(i.w * zoom + 8 for i in ims[:8]) + 8
    sheet = Image.new("RGB", (max(W, 1100), 0), (40, 40, 40))
    filas = [ims[:8], ims[8:14], ims[14:]]
    H = sum(max(i.h for i in f) * zoom + 12 for f in filas) + 8
    sheet = Image.new("RGB", (max(W, 1100), H), (40, 40, 40))
    y = 6
    for fila in filas:
        x = 6
        for i in fila:
            im = Image.new("RGB", (i.w, i.h), (0, 0, 0))
            for yy in range(i.h):
                for xx in range(i.w):
                    if i.p[yy][xx]:
                        im.putpixel((xx, yy), (190, 240, 255))
            sheet.paste(im.resize((i.w * zoom, i.h * zoom), Image.NEAREST), (x, y))
            x += i.w * zoom + 8
        y += max(i.h for i in fila) * zoom + 12
    sheet.save(ruta)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--salida", default=os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "Icons.cpp"))
    ap.add_argument("--vista", help="PNG con una hoja de contacto ampliada")
    a = ap.parse_args()
    escribir_cpp(a.salida)
    print("escrito", os.path.normpath(a.salida))
    if a.vista:
        vista(a.vista)
        print("vista", a.vista)


if __name__ == "__main__":
    main()
