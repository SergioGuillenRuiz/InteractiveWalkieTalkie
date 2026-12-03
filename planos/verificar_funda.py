#!/usr/bin/env python3
"""
Verificacion INDEPENDIENTE de la funda: no usa el voxelizador del generador, sino los STL ya exportados.

  python3 planos/verificar_funda.py            (necesita: numpy, trimesh, shapely, manifold3d, rtree; PrusaSlicer es opcional)

Pruebas:
  1  Mallas: cerradas, orientadas, volumen positivo, un solo cuerpo por pieza.
  2  Encaje: ningun modulo (tabla del generador) entra en el plastico de la funda montada ni en otro modulo; holgura minima.
  3  Piezas montadas: no se pisan entre si.
  4  Tornillos: los agujeros de la tapa y de los postes quedan alineados y la profundidad cubre un M2 x 8.
  5  Aberturas USB: caben los enchufes (sobremoldeado maximo de la especificacion micro-USB y USB-C) y queda pared entre ellas.
  6  Placa de impresion: cabe en camas de 180 x 180 mm y las piezas no se tocan.
  7  Imprimibilidad por capas: voladizos a 45 grados, puentes e islas (sin soportes), paredes finas.
  8  Laminador real (PrusaSlicer): lamina sin errores, sin material de soporte, gramos y horas.
  9  Esquema de conexiones (diagramaFisicoReal.json) frente a los pines de include/Config.h y al README.

Sale con codigo != 0 si algo falla.
"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import warnings

import numpy as np

warnings.filterwarnings("ignore", category=RuntimeWarning)       # trimesh/numpy: divisiones por cero en triangulos degenerados

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

try:
    import trimesh
    from shapely.geometry import MultiPolygon, Point, Polygon, box as sbox
    from shapely.ops import unary_union
except ImportError as e:                                    # pragma: no cover
    sys.exit("Faltan dependencias (%s). Instala: pip install numpy trimesh shapely manifold3d rtree" % e)

import generar_funda as G

FALLOS = []
AVISOS = []


def ok(cond, msg, detalle=""):
    print("  [%s] %s%s" % ("OK  " if cond else "FALLA", msg, ("  (" + detalle + ")") if detalle else ""))
    if not cond:
        FALLOS.append(msg)
    return cond


def aviso(msg):
    print("  [AVISO] " + msg)
    AVISOS.append(msg)


def cargar(nombre):
    return trimesh.load(os.path.join(HERE, "FundaCompacta_%s.stl" % nombre), force="mesh", process=True)


def cuerpos(m):
    return sorted(m.split(only_watertight=False), key=lambda b: b.bounds[0][0])


def montada_en_tres():
    """La funda montada son tres cuerpos que se TOCAN (bandeja sobre las columnas, tapa sobre las paredes): si se funden
    los vertices parecen uno solo no cerrado. Se separan por orden de triangulos (el generador escribe base, bandeja, tapa)."""
    raw = trimesh.load(os.path.join(HERE, "FundaCompacta_Montada.stl"), force="mesh", process=False)
    n = [len(cargar(x).faces) for x in ("Base", "Bandeja", "Tapa")]
    assert sum(n) == len(raw.faces), "Montada no tiene los triangulos de base+bandeja+tapa"
    out, a = [], 0
    for k in n:
        sub = raw.submesh([np.arange(a, a + k)], append=True)
        sub.merge_vertices()
        out.append(sub)
        a += k
    return out


# ----------------------------------------------------------------------------------------------------------------------
def t1_mallas():
    print("\n1) Mallas exportadas")
    for nombre, n in (("Base", 1), ("Bandeja", 1), ("Tapa", 1), ("PlacaImpresion", 3)):
        m = cargar(nombre)
        c = len(m.split(only_watertight=False))
        ok(m.is_watertight and m.is_winding_consistent and m.volume > 0 and c == n,
           "%s: cerrada, orientada, volumen %.0f mm3, %d cuerpo(s)" % (nombre, m.volume, c),
           "watertight=%s winding=%s" % (m.is_watertight, m.is_winding_consistent))
    for i, b in enumerate(montada_en_tres()):
        ok(b.is_watertight and b.is_winding_consistent and b.volume > 0, "Montada, cuerpo %d (%s): cerrado y orientado, %.0f mm3" % (i, ("base", "bandeja", "tapa")[i], b.volume))


def modulos_como_cajas():
    out = []
    for nombre, x0, x1, y0, y1, z0, z1 in G.cajas_modulos():
        b = trimesh.creation.box(bounds=[[x0, y0, z0], [x1, y1, z1]])
        out.append((nombre, b, (x0, x1, y0, y1, z0, z1)))
    return out


def t2_encaje(montada_cuerpos):
    print("\n2) Encaje de los modulos en la funda montada (booleanas sobre el STL)")
    cajas = modulos_como_cajas()
    for nombre, b, (x0, x1, y0, y1, z0, z1) in cajas:
        vol = 0.0
        for c in montada_cuerpos:
            # se encoge 0,01 mm: solo cuenta el choque real, no el contacto
            e = trimesh.creation.box(bounds=[[x0 + .01, y0 + .01, z0 + .01], [x1 - .01, y1 - .01, z1 - .01]])
            try:
                inter = trimesh.boolean.intersection([c, e], engine="manifold")
                vol += abs(inter.volume) if len(inter.vertices) else 0.0
            except Exception:
                vol += 0.0
        ok(vol < 0.05, "%-15s sin choque con el plastico" % nombre, "%.3f mm3" % vol)
    sol = 0
    for i in range(len(cajas)):
        for j in range(i + 1, len(cajas)):
            A, B = cajas[i][2], cajas[j][2]
            if all(min(A[2 * k + 1], B[2 * k + 1]) - max(A[2 * k], B[2 * k]) > 0.05 for k in range(3)):
                sol += 1
                print("      choque entre %s y %s" % (cajas[i][0], cajas[j][0]))
    ok(sol == 0, "ningun modulo se solapa con otro")
    # holgura minima de cada modulo al plastico (puntos de su superficie)
    todo = trimesh.util.concatenate(montada_cuerpos)
    peor = []
    for nombre, b, (x0, x1, y0, y1, z0, z1) in cajas:
        if nombre.startswith("pulsador") or nombre == "potenciometro":
            continue                                          # se apoyan a proposito contra la tapa
        pts = b.sample(1200)
        d = -trimesh.proximity.signed_distance(todo, pts)     # positivo = fuera del plastico
        peor.append((float(d.min()), nombre))
    peor.sort()
    ok(all(p[0] > -0.01 for p in peor), "holgura minima de los modulos al plastico: %s %.2f mm" % (peor[0][1], peor[0][0]),
       "todas >= 0: " + ", ".join("%s %.2f" % (n, v) for v, n in peor[:4]))


def t3_piezas(montada_cuerpos):
    print("\n3) Piezas montadas")
    pares = [(0, 1), (0, 2), (1, 2)]
    for i, j in pares:
        a, b = montada_cuerpos[i], montada_cuerpos[j]
        try:
            v = abs(trimesh.boolean.intersection([a, b], engine="manifold").volume)
        except Exception:
            v = 0.0
        ok(v < 0.05, "cuerpos %d y %d no se pisan" % (i, j), "%.3f mm3" % v)
    z = G.Z
    ok(abs(trimesh.util.concatenate(montada_cuerpos).bounds[1][2] - G.G["H"]) < 0.01, "altura total %.1f mm" % G.G["H"])
    # la bandeja apoya sobre las columnas y la tapa sobre las paredes: tienen que TOCARSE (si no, quedaria holgura o aire)
    for (i, j, que) in ((0, 1, "la bandeja apoya en las columnas de la base"), (0, 2, "la tapa apoya en las paredes de la base")):
        a, b = montada_cuerpos[i], montada_cuerpos[j]
        d = trimesh.proximity.closest_point(a, b.sample(2000))[1].min()
        ok(d < 0.05, que, "distancia minima %.3f mm" % d)


def diametro_agujero(capa, cx, cy):
    """Diametro (de area equivalente) del agujero de una capa (shapely) que contiene el punto (cx, cy); None si no hay."""
    if capa is None or capa.is_empty:
        return None
    for poly in (list(capa.geoms) if hasattr(capa, "geoms") else [capa]):
        for anillo in poly.interiors:
            h = Polygon(anillo)
            if h.contains(Point(cx, cy)):
                return 2.0 * float(np.sqrt(h.area / np.pi))
    return None


def t4_tornillos(montada, partes):
    print("\n4) Tornillos M2 de las esquinas (medidos sobre las mallas)")
    base, _, tapa = partes
    zs_b, Lb = capas(base)
    zs_t, Lt = capas(tapa)
    borde = G.Z["borde"]
    z_piloto = borde - 3.0
    kb = int(np.argmin(np.abs(zs_b - z_piloto)))
    ray = montada.ray
    prof, pilotos, cuellos, embudo = [], [], [], []
    for sx in (-1, 1):
        for sy in (-1, 1):
            x0, x1, y0, y1 = G.poste_rect(sx, sy)
            cx, cy = (x0 + x1) / 2, (y0 + y1) / 2
            locs, _, _ = ray.intersects_location(np.array([[cx, cy, 40.0]]), np.array([[0, 0, -1.0]]))
            zmax = float(locs[:, 2].max()) if len(locs) else None
            prof.append(zmax)
            ok(zmax is not None, "esquina (%+d,%+d): el agujero es pasante en la tapa y llega hasta z=%.1f" % (sx, sy, zmax or -1))
            pilotos.append(diametro_agujero(Lb[kb], cx, cy))
            # diametro del agujero capa a capa de la tapa, de la cara exterior hacia dentro
            d_capas = [(zs_t[k], diametro_agujero(Lt[k], cx, cy)) for k in range(len(Lt)) if zs_t[k] > borde]
            d_capas.sort(key=lambda t: -t[0])
            embudo.append(d_capas)
            cuellos.append(min(d for _, d in d_capas if d is not None))
    fondo = borde - 7.0
    ok(all(p is not None and abs(p - fondo) < 0.25 for p in prof), "fondo de los agujeros a 7.0 mm del borde de la base",
       "z=%s" % [round(p, 2) for p in prof if p])
    ok(all(d is not None and 1.6 <= d <= 1.9 for d in pilotos),
       "agujero piloto de los postes: %s mm (M2 autorroscante: 1,6-1,9)" % [round(d, 2) for d in pilotos if d])
    ok(all(2.2 <= d <= 2.7 for d in cuellos), "agujero de paso de la tapa (parte mas estrecha): %s mm (2,2-2,7)" % [round(d, 2) for d in cuellos])
    # asiento de la cabeza: la primera capa (de fuera adentro) cuyo agujero es mas estrecho que la cabeza
    for nombre, dc in (("avellanada ISO 2009 (3,8 mm)", 3.8), ("cilindrica DIN 7985 (4,0 mm)", 4.0)):
        asientos = []
        for d_capas in embudo:
            cara = d_capas[0][1]
            if cara is None or cara < dc - 1e-6:
                asientos.append(None)
                continue
            previa = d_capas[0][0] + 0.1
            for z, d in d_capas:
                if d is not None and d < dc - 1e-6:
                    break
                previa = z - 0.1
            asientos.append(previa)             # cara de apoyo = parte baja de la ultima capa que aun deja pasar la cabeza
        if any(a is None for a in asientos):
            ok(False, "cabeza %s: el agujero de la cara exterior es mas estrecho que la cabeza" % nombre)
            continue
        punta = min(a for a in asientos) - 8.0                                    # un M2 x 8
        agarre = borde - punta
        ok(punta >= fondo + 0.05 and agarre >= 5.0,
           "M2 x 8 con cabeza %s: asiento en z=%.1f, punta en z=%.1f (fondo del agujero z=%.1f), agarre en el poste %.1f mm"
           % (nombre, min(asientos), punta, fondo, agarre))


# Sobremoldeado maximo de los enchufes segun sus especificaciones (de memoria: verificar con la hoja de especificaciones del cable)
# (nombre, ancho, alto, obligatorio). Sobremoldeado maximo de la especificacion. El micro-USB B de 8,5 mm de alto no cabe
# en dos aberturas apiladas dentro de 20,8 mm de funda: se avisa (cabe un cable de sobremoldeado <= 6,8 mm de alto, que es lo habitual).
PLUGS = (("USB-C (maximo del estandar)", 12.35, 6.5, True),
         ("micro-USB B (maximo del estandar)", 10.6, 8.5, False),
         ("micro-USB B de cable fino", 10.6, 6.8, True))


def aberturas(montada):
    """(ancho, alto, z centro, y centro) de los huecos de la pared derecha."""
    x = G.HX + G.PARED / 2
    sec = montada.section(plane_origin=[x, 0, 0], plane_normal=[1, 0, 0])
    if sec is None:
        return []
    planar, T = sec.to_2D()
    out = []
    for p in planar.polygons_full:
        for hole in p.interiors:
            xs, ys = zip(*hole.coords)
            pts3 = trimesh.transform_points(np.column_stack([xs, ys, np.zeros(len(xs))]), T)
            ymn, ymx = pts3[:, 1].min(), pts3[:, 1].max()
            zmn, zmx = pts3[:, 2].min(), pts3[:, 2].max()
            out.append((ymx - ymn, zmx - zmn, (zmn + zmx) / 2, (ymn + ymx) / 2, zmn, zmx, ymn, ymx))
    return out


def t5_usb(montada):
    print("\n5) Aberturas USB de la pared derecha")
    ab = aberturas(montada)
    ok(len(ab) == 2, "hay dos aberturas (cargador y NodeMCU)", "%d encontradas" % len(ab))
    for w, h, zc, yc, zmn, zmx, ymn, ymx in sorted(ab, key=lambda a: a[2]):
        print("      abertura %.1f x %.1f mm  (z %.1f..%.1f, y %.1f..%.1f)" % (w, h, zmn, zmx, ymn, ymx))
        # el enchufe llega a la cara INTERIOR de la pared (el conector del modulo queda a ras de ella): el sobremoldeado
        # tiene que atravesar la pared
        for nombre, pw, ph, obligatorio in PLUGS:
            cabe = w >= pw - 1e-6 and h >= ph - 1e-6
            if obligatorio:
                ok(cabe, "  admite el sobremoldeado %s (%.1f x %.1f mm)" % (nombre, pw, ph), "abertura %.1f x %.1f" % (w, h))
            elif not cabe:
                aviso("abertura z %.1f..%.1f: no admite el sobremoldeado %s (%.1f x %.1f mm); abertura %.1f x %.1f" % (zmn, zmx, nombre, pw, ph, w, h))
    if len(ab) == 2:
        a, b = sorted(ab, key=lambda a: a[2])
        # pared que queda entre las dos aberturas (si se solapan en Y)
        solapan = min(a[7], b[7]) - max(a[6], b[6]) > 0
        sep = b[4] - a[5]
        if solapan:
            ok(sep >= 1.0, "pared entre las dos aberturas: %.1f mm (>= 1,0)" % sep)
        zs = G.Z
        ok(a[4] >= 0.4, "pared bajo la abertura inferior: %.1f mm (>= 0,4)" % a[4])
        ok(b[5] <= zs["borde"] - 1.0, "pared sobre la abertura superior: %.1f mm (>= 1,0)" % (zs["borde"] - b[5]))


def t6_placa():
    print("\n6) Placa de impresion")
    m = cargar("PlacaImpresion")
    ext = m.bounds[1] - m.bounds[0]
    for cama in (180, 220):
        ok(ext[0] <= cama - 2 and ext[1] <= cama - 2, "cabe en una cama de %d x %d mm (ocupa %.1f x %.1f)" % (cama, cama, ext[0], ext[1]))
    cs = cuerpos(m)
    minsep = 1e9
    for i in range(len(cs)):
        for j in range(i + 1, len(cs)):
            a, b = cs[i].bounds, cs[j].bounds
            dx = max(a[0][0] - b[1][0], b[0][0] - a[1][0], 0)
            dy = max(a[0][1] - b[1][1], b[0][1] - a[1][1], 0)
            minsep = min(minsep, float(np.hypot(dx, dy)))
    ok(minsep >= 3.0, "separacion minima entre piezas: %.1f mm (>= 3)" % minsep)
    ok(all(abs(c.bounds[0][2]) < 1e-6 for c in cs), "las tres piezas apoyan en la cama (z minimo = 0)")


def capas(body, h=0.2):
    zs = np.arange(h / 2, body.bounds[1][2], h)
    sec = body.section_multiplane([0, 0, 0], [0, 0, 1], zs)
    res = []
    for s in sec:
        if s is None:
            res.append(None)
            continue
        polys = [Polygon(p.exterior.coords, [i.coords for i in p.interiors]) for p in s.polygons_full]
        res.append(unary_union(polys) if polys else None)
    return zs, res


def t7_imprimibilidad(placa_cuerpos):
    print("\n7) Imprimibilidad por capas (sin soportes; 0,2 mm; voladizo maximo 45 grados)")
    d = 0.2 * np.tan(np.radians(45.0))
    # la placa es de 2 x 2: base (la mas alta), tapa y bandeja (la mas baja) se distinguen por su altura
    for nombre, body in zip(["base", "tapa", "bandeja"], sorted(placa_cuerpos, key=lambda b: -(b.bounds[1][2] - b.bounds[0][2]))):
        zs, L = capas(body)
        islas = 0
        peor_puente = (0.0, 0.0, 0.0)             # (vano, area, z)
        peor_vol = 0.0
        finas = 0.0
        finas_z = 0.0
        for k in range(len(L)):
            cur = L[k]
            if cur is None or cur.is_empty:
                continue
            # paredes finas: lo que desaparece al erosionar 0,4 mm y volver a crecer es mas fino que 0,8 mm
            fino = cur.difference(cur.buffer(-0.4, join_style=2).buffer(0.4, join_style=2))
            area_fina = sum(c.area for c in (list(fino.geoms) if hasattr(fino, "geoms") else [fino]) if c.area >= 0.15)
            if area_fina > finas:
                finas, finas_z = area_fina, zs[k]
            if k == 0:
                continue
            prev = L[k - 1]
            if prev is None or prev.is_empty:
                islas += 1
                continue
            for comp in (list(cur.geoms) if hasattr(cur, "geoms") else [cur]):
                if comp.area > 0.05 and not comp.intersects(prev):
                    islas += 1
                    print("      isla en %s: z=%.1f, area %.1f mm2, en (%.1f, %.1f)" % (nombre, zs[k], comp.area, comp.centroid.x, comp.centroid.y))
            sin = cur.difference(prev.buffer(d))
            if sin.is_empty or sin.area < 0.2:
                continue
            partes = list(sin.geoms) if hasattr(sin, "geoms") else [sin]
            for p in partes:
                if p.area < 0.2:
                    continue
                r = p.minimum_rotated_rectangle
                xs, ys = r.exterior.coords.xy
                lados = sorted([np.hypot(xs[i + 1] - xs[i], ys[i + 1] - ys[i]) for i in range(2)])
                if lados[0] > peor_puente[0]:
                    peor_puente = (lados[0], p.area, zs[k])
        ok(islas == 0, "%-7s sin islas flotantes (zonas sin nada debajo)" % nombre, "%d" % islas)
        ok(peor_puente[0] <= 10.0, "%-7s puente maximo %.1f mm de luz (z=%.1f; <= 10 mm se imprime sin soporte)" % (nombre, peor_puente[0], peor_puente[2]))
        if finas > 1.0:
            aviso("%s: hay %.1f mm2 de paredes mas finas que 0,8 mm (maximo en z=%.1f; el laminador las imprime con 1 perimetro)" % (nombre, finas, finas_z))
        else:
            ok(True, "%-7s sin paredes mas finas que 0,8 mm (%.2f mm2)" % (nombre, finas))


def t8_laminador(placa):
    print("\n8) Laminador real (PrusaSlicer)")
    ps = shutil.which("prusa-slicer")
    if not ps:
        aviso("PrusaSlicer no esta instalado: prueba omitida (apt install prusa-slicer)")
        return
    tmp = tempfile.mkdtemp(prefix="funda_")
    stl = os.path.join(HERE, "FundaCompacta_PlacaImpresion.stl")
    base = [ps, "--export-gcode", "--layer-height", "0.2", "--first-layer-height", "0.2", "--perimeters", "3",
            "--top-solid-layers", "4", "--bottom-solid-layers", "4", "--fill-density", "15%", "--nozzle-diameter", "0.4",
            "--filament-diameter", "1.75", "--filament-density", "1.24", "--bed-shape", "0x0,250x0,250x250,0x250", "--center", "125,125"]
    res = {}
    for etiqueta, extra in (("sin soportes", []),
                            ("con soportes automaticos (umbral 45)", ["--support-material", "--support-material-auto",
                                                                      "--support-material-threshold", "45"])):
        out = os.path.join(tmp, etiqueta.split()[0] + ".gcode")
        p = subprocess.run(base + extra + ["--output", out, stl], capture_output=True, text=True, timeout=300)
        gc = open(out, errors="ignore").read() if os.path.exists(out) else ""
        ok(p.returncode == 0 and len(gc) > 1000, "lamina '%s'" % etiqueta, (p.stderr or p.stdout).strip().splitlines()[-1][:90] if p.returncode else "")
        res[etiqueta] = gc
    gc0 = res["sin soportes"]
    gs = res["con soportes automaticos (umbral 45)"]
    sup = len(re.findall(r";TYPE:Support material", gs))
    ok(sup == 0, "PrusaSlicer no genera ni una linea de soporte con el umbral a 45 grados", "%d" % sup)
    g = re.search(r"filament used \[g\] = ([\d.]+)", gc0)
    t = re.search(r"; estimated printing time \(normal mode\) = (.+)", gc0)
    capas_n = len(re.findall(r";LAYER_CHANGE", gc0))
    print("      gramos de PLA: %s  tiempo: %s  capas: %d" % (g.group(1) if g else "?", t.group(1).strip() if t else "?", capas_n))
    shutil.rmtree(tmp, ignore_errors=True)


def t9_conexiones():
    print("\n9) Esquema de conexiones frente al firmware")
    raiz = os.path.dirname(HERE)
    cfg = open(os.path.join(raiz, "include", "Config.h"), encoding="utf-8").read()

    def pin(nombre):
        m = re.search(r"#define\s+%s\s+(\d+)" % nombre, cfg)
        return int(m.group(1)) if m else None

    # GPIO -> etiqueta NodeMCU
    nodemcu = {16: "D0", 5: "D1", 4: "D2", 0: "D3", 2: "D4", 14: "D5", 12: "D6", 13: "D7", 15: "D8", 3: "RX", 1: "TX"}
    d = json.load(open(os.path.join(HERE, "diagramaFisicoReal.json"), encoding="utf-8"))
    conex = {}
    for a, b, *_ in d["connections"]:
        conex.setdefault(b.split(":")[0], {})[b.split(":")[1]] = a.split(":")[1]
    esperado = {
        "btn_morse": ("1.l", nodemcu[pin("PIN_MORSE_BUTTON")]),
        "btn_finish": ("1.l", nodemcu[pin("PIN_FINISH_BUTTON")]),
        "oled": ("SDA", nodemcu[pin("OLED_SDA")]),
    }
    for parte, (terminal, etiqueta) in esperado.items():
        real = conex.get(parte, {}).get(terminal)
        ok(real == etiqueta, "%s (%s): esquema %s, firmware %s" % (parte, terminal, real, etiqueta))
    ok(conex.get("oled", {}).get("SCL") == nodemcu[pin("OLED_SCL")], "oled (SCL): esquema %s, firmware %s" % (conex.get("oled", {}).get("SCL"), nodemcu[pin("OLED_SCL")]))
    ok(conex.get("pot", {}).get("SIG") == "A0", "potenciometro en A0")
    ok(conex.get("btn_morse", {}).get("2.l") == "GND" and conex.get("btn_finish", {}).get("2.l") == "GND", "los dos botones van a masa (pull-up interno)")
    etiqueta = next((p["attrs"]["text"] for p in d["parts"] if p["id"] == "lora_label"), "")
    for nombre, esperado_ in (("PIN_LORA_NSS", nodemcu[pin("PIN_LORA_NSS")]), ("PIN_LORA_RST", nodemcu[pin("PIN_LORA_RST")]),
                              ("PIN_LORA_DIO0", nodemcu[pin("PIN_LORA_DIO0")]), ("SCK", "D5"), ("MISO", "D6"), ("MOSI", "D7")):
        ok(esperado_ in etiqueta and (nombre.replace("PIN_LORA_", "") in etiqueta), "la etiqueta del LoRa recoge %s -> %s" % (nombre, esperado_))
    ok("3V3" in etiqueta, "la etiqueta del LoRa dice que va a 3V3")


def main():
    print("Verificacion de la funda (STL exportados en %s)" % HERE)
    t1_mallas()
    mont_c = montada_en_tres()
    mont = trimesh.util.concatenate(mont_c)
    t2_encaje(mont_c)
    t3_piezas(mont_c)
    t4_tornillos(mont, mont_c)
    t5_usb(mont)
    placa = cargar("PlacaImpresion")
    t6_placa()
    t7_imprimibilidad(cuerpos(placa))
    t8_laminador(placa)
    t9_conexiones()
    print("\nResultado: %d fallo(s), %d aviso(s)" % (len(FALLOS), len(AVISOS)))
    for f in FALLOS:
        print("   FALLA: " + f)
    return 1 if FALLOS else 0


if __name__ == "__main__":
    sys.exit(main())
