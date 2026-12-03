# Funda del walkie-talkie

## Funda compacta (la actual)

![Funda compacta](FundaCompactaPreview.png)

| | Original (`original/`) | **Compacta** | |
|---|---|---|---|
| Exterior | 100 × 40 × 29 mm | **58,6 × 42,0 × 19,2 mm** | |
| Volumen exterior | 116 cm³ | **47 cm³** | −59 % |
| Huella | 40,0 cm² | **24,6 cm²** | −38 % |
| Grosor | 29 mm | **19,2 mm** | −34 % |
| Plástico | — | ~16 g de PLA (base 12,7 g + tapa 3,2 g; con paredes de 1,6 mm salen casi macizas) | |

**Cómo se miniaturiza:** la funda original ponía los módulos en fila. La nueva los **apila** en tres capas, de la cara al fondo:

1. **Cara:** el OLED a la izquierda; a la derecha, los dos pulsadores (A arriba, B debajo) y la ranura del potenciómetro.
2. **Medio:** el NodeMCU, **debajo del OLED**, con el conector micro-USB a ras de la pared derecha (agujero de 9,6 × 4,4 mm) para programar y cargar sin abrir.
3. **Fondo:** el módulo LoRa y la batería, **uno junto al otro**. La antena (pigtail u.FL → SMA de panel, agujero de Ø 6,4 mm) sale por la pared superior, encima del módulo LoRa.

La tapa se cierra con **4 tornillos M2 × 8** (autorroscantes, en los postes de las esquinas), lleva una pestaña de centrado y dos lengüetas que sujetan el OLED, y dos paredes bajo cada pulsador que sujetan su cuerpo.

### Archivos

| Archivo | Para qué |
|---|---|
| `FundaCompacta_PlacaImpresion.stl` | **Lo que hay que imprimir**: base y tapa en la misma placa (la tapa boca abajo, con su cara exterior en la cama) |
| `FundaCompacta_Base.stl`, `FundaCompacta_Tapa.stl` | Cada pieza por separado (la tapa ya va boca abajo) |
| `FundaCompacta_Montada.stl` | Solo para **ver** la funda cerrada (dos cuerpos en contacto: no es para imprimir) |
| `FundaCompactaPreview.png` | Despiece, tapa de frente y corte con los módulos |
| `generar_funda.py` | El generador (solo `numpy` y `Pillow`); **toda la funda sale de la tabla de medidas de su cabecera** |
| `original/` | La funda anterior (100 × 40 × 29), por si prefieres la holgada |
| `diagramaFisicoReal.json` | Esquema de conexiones (Wokwi) |

Impresión: PLA o PETG, capa de 0,2 mm, 3 perímetros, **sin soportes** (la tapa va boca abajo; los voladizos son de ~2 mm y el puente más largo es el agujero USB, de 9,6 mm). Las mallas son cerradas (cada arista pertenece a exactamente 2 triángulos, sin caras degeneradas): el generador lo comprueba al escribirlas.

### Medidas que tienes que confirmar con un calibre

El generador usa las medidas **nominales** de los componentes genéricos del BOM; no he podido medir tus módulos. Si alguno difiere, edita la tabla `MODULOS` (y, si hace falta, `VENTANA`, `RANURA` o `BOTON_*`) de `generar_funda.py` y ejecuta `python3 planos/generar_funda.py`: la funda se recalcula entera y el script **comprueba que ningún módulo choque con la funda ni con otro módulo** (si choca, lo dice y termina con error).

| Módulo | Supuesto | Qué mirar |
|---|---|---|
| OLED 1,5″ 128×128 | placa 36 × 38 × 4 mm, área activa 27 × 27 mm centrada | el tamaño de la placa y que el área activa quede dentro de la ventana de 29,4 mm |
| NodeMCU | 48,3 × 25,6 mm, 5,4 mm de grueso **sin patillas** | si tienes las patillas soldadas hacia abajo, suman ~8 mm de grueso: suelda los cables directamente a los pads o corta/desuelda las patillas |
| LoRa | 17 × 16 × 3,6 mm (tipo Ra-02/RFM95) | si es otro encapsulado, cambia `lora` |
| Batería | LiPo plana 5 × 25 × 35 mm (502535, ~500 mAh) | **tu batería puede ser otra** (el BOM dice «3,2 V LiPo» sin tamaño); cambia `bateria`. Una celda más gruesa sube el grosor total 1:1 |
| Pulsadores | táctiles de 6 × 6 mm, cuerpo de 3,5 mm | el agujero de 4,8 mm es el de la funda original |
| Potenciómetro | ranura de 1,8 × 13,8 mm (la original) | solo hay ranura: el potenciómetro (de bajo perfil, ≤ 4,5 mm) se pega por detrás |

> **Cargar la batería:** el USB del NodeMCU **no** carga una LiPo. Hace falta un cargador (p. ej. un TP4056, de 26 × 17 mm) y **hoy no tiene hueco** en la funda: cabría alargándola unos 28 mm, o usando una celda con protección y cargador integrados. Es parte de la decisión de hardware pendiente de la batería (ver `path.md`); cuando la tomes, se añade al generador.

> **Aún más pequeña:** el OLED es el que manda en el tamaño. Un **Wemos D1 mini** (34 × 26 mm) debería servir con este firmware (los GPIO de D0, D1, D2, D3, D4, D8, RX y A0 son los mismos que en el NodeMCU; sin probarlo en la placa) cambiando solo la placa en `platformio.ini`. Acorta unos 14 mm el hueco de la placa, pero la huella sigue limitada por el OLED, así que el ahorro real sería de pocos milímetros.
