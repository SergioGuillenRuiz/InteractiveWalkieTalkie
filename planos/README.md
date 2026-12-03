# Funda del walkie-talkie

**Regla de diseño: toda la electrónica va dentro** (batería, cargador, LoRa **con su antena**, NodeMCU, OLED, pulsadores,
potenciómetro e interruptor). Fuera solo quedan los **dos cables USB** (carga y programación) y los mandos que hay que tocar
(pulsadores, deslizador y palanca del interruptor).

![Funda compacta](FundaCompactaPreview.png)

| | Original (`original/`) | **Compacta** | |
|---|---|---|---|
| Exterior | 100 × 40 × 29 mm | **59,6 × 45,2 × 20,8 mm** | |
| Volumen exterior | 116 cm³ | **56 cm³** | −52 % |
| Huella | 40,0 cm² | **26,9 cm²** | −33 % |
| Grosor | 29 mm | **20,8 mm** | −28 % |
| Plástico | — | ~22 g de PLA (base 14 g, bandeja 4 g, tapa 4 g; con paredes de 1,6 mm salen casi macizas) | |

La original dejaba fuera el cargador y la antena (esta última, sobresaliendo). Esta lleva **todo dentro** y aun así ocupa la mitad.

## Cómo está montada

Tres piezas impresas y tres capas, de la cara al fondo:

1. **Tapa** (cara): ventana del OLED, agujeros de los pulsadores A y B y ranura del deslizador. Lleva el potenciómetro deslizante
   pegado por detrás. Se cierra con **4 tornillos M2 × 8** (autorroscantes, en los postes de las esquinas).
2. **Capa media**, sobre la **bandeja** (pieza aparte, plana, sin soportes): el **NodeMCU** (con su micro-USB a ras de la pared
   derecha, para programar), la **antena interna** pegada a la pared superior y el **interruptor** de la batería en la pared izquierda
   (la palanca asoma por una ranura de 3,6 × 1,8 mm). Encima va el OLED, justo debajo de la tapa.
3. **Fondo**: la **batería** (de canto, a la izquierda), el **cargador** (con su USB a ras de la pared derecha, debajo del USB del
   NodeMCU) y el módulo **LoRa** (arriba a la derecha, debajo de la antena). La bandeja se apoya en cuatro columnas que salen del suelo
   por huecos libres y deja **dos ventanas de cableado** (una junto al interruptor y otra junto al borde inferior, hacia el cargador).

**Las dos aberturas de la pared derecha:** la **de abajo** es el USB del **cargador** (cable de carga); la **de arriba** es el USB del
**NodeMCU** (solo para programarlo y ver el registro serie). La batería no se carga por el USB del NodeMCU.

### Orden de montaje

1. Pega la **antena** a la pared superior y el **interruptor** a la izquierda (cinta de doble cara o una gota de cianoacrilato; la palanca
   por su ranura).
2. En el fondo, cada pieza en su hueco (los topes bajos las sujetan): batería, LoRa y cargador con el USB en su abertura.
3. Pasa los cables por las dos ventanas de la bandeja (junto al interruptor y junto al borde inferior, hacia el cargador) y apoya la **bandeja** sobre sus cuatro columnas.
4. NodeMCU sobre la bandeja (los topes lo centran y el USB queda en su abertura), después el OLED, con la tapa ya preparada.
5. Cierra con los cuatro tornillos. **Comprueba los cables antes de cerrar:** no deben quedar pillados entre la tapa y el OLED.

### Antena interna (tu decisión de hardware)

Hay una franja libre de metal de **46 × 5,8 × 5,2 mm** pegada a la pared superior, encima del LoRa y lejos de la batería (que es metal y
detunea). Cabe un **muelle de 868 MHz** (Ø ≤ 5 mm) o una **antena FPC adhesiva**; se suelda o conecta (u.FL) a la antena del módulo LoRa.
Una antena interna **rinde peor que una externa** (cuenta con un alcance sensiblemente menor); el firmware no lo compensa. Si prefieres
más alcance, la única opción es sacarla al exterior, lo que rompe la regla de «todo dentro».

### ⚠️ Antes de cargar la batería: comprueba su química

Tu lista de materiales dice «3,2 V LiPo». Una celda de **3,2 V nominal** es casi seguro **LiFePO4** (carga hasta 3,65 V); una LiPo/Li-ion
es de **3,7 V** nominal (carga hasta 4,2 V). **Un TP4056 corriente carga a 4,2 V: sobrecargaría una LiFePO4** (se degrada y puede arder).

* LiPo / Li-ion → cargador **TP4056** (con protección DW01 si la celda no la lleva).
* LiFePO4 → un cargador **específico para LiFePO4** (p. ej. módulos con CN3058). **No uses un TP4056.**

La funda reserva **26 × 17 × 4,8 mm** para cualquiera de los dos. Alimentación del NodeMCU (no lo he podido comprobar sin las piezas): una
LiFePO4 (2,8-3,6 V) puede ir **directa al pin 3V3**, saltándose el regulador; una Li-ion (3,0-4,2 V) por VIN **no da 3,3 V estables** con el
AMS1117 de la placa en cuanto baja de ~4 V, y por 3V3 supera el máximo del ESP8266 (3,6 V): necesita un regulador de baja caída.

## Archivos

| Archivo | Para qué |
|---|---|
| `FundaCompacta_PlacaImpresion.stl` | **Lo que hay que imprimir**: base, bandeja y tapa en la misma placa (la tapa boca abajo, con su cara exterior en la cama) |
| `FundaCompacta_Base.stl`, `FundaCompacta_Bandeja.stl`, `FundaCompacta_Tapa.stl` | Cada pieza por separado (la bandeja ya va plana y la tapa boca abajo) |
| `FundaCompacta_Montada.stl` | Solo para **ver** la funda cerrada (cuerpos en contacto: no es para imprimir) |
| `FundaCompactaPreview.png` | Despiece, tapa de frente, plantas de las tres capas y corte con los módulos |
| `generar_funda.py` | El generador (solo `numpy` y `Pillow`); **toda la funda sale de la tabla de medidas de su cabecera** |
| `original/` | La funda anterior (100 × 40 × 29), por si prefieres la holgada |
| `diagramaFisicoReal.json` | Esquema de conexiones (Wokwi) |

Impresión: PLA o PETG, capa de 0,2 mm, 3 perímetros, **sin soportes** (la tapa va boca abajo y la bandeja plana; los voladizos son de
~2 mm y el puente más largo es la abertura USB de 9,6 mm). Las mallas son cerradas (cada arista pertenece a exactamente 2 triángulos, sin
caras degeneradas) y el generador **comprueba que ningún módulo choque con la funda ni con otro módulo** y que las tres piezas encajen
sin pisarse (si choca, lo dice y termina con error).

## Medidas que tienes que confirmar con un calibre

El generador usa las medidas **nominales** de los componentes genéricos; no he podido medir tus módulos. Si alguno difiere, edita la
tabla `MODULOS` de `generar_funda.py` y ejecuta `python3 planos/generar_funda.py`: la funda se recalcula entera.

| Módulo | Supuesto | Qué mirar |
|---|---|---|
| OLED 1,5″ 128×128 | placa 36 × 38 × 4 mm, área activa 27 × 27 mm centrada | el tamaño de la placa y que el área activa quede dentro de la ventana de 29,4 mm |
| NodeMCU | 48,3 × 25,6 mm, 5,4 mm de grueso **sin patillas** | si tienes las patillas soldadas hacia abajo, suman ~8 mm: suelda los cables directamente a los pads o corta las patillas |
| LoRa | 17 × 16 × 3,6 mm (tipo Ra-02/RFM95) | si es otro encapsulado, cambia `lora` |
| Batería | 5 × 25 × 35 mm (502535, ~500 mAh), colocada de canto | **la tuya puede ser otra**; cambia `bateria` (el generador recalcula el ancho, el alto y la franja de la antena) |
| Cargador | 26 × 17 × 4,8 mm, USB en el extremo corto | la medida real de tu módulo y la posición/altura de su conector USB |
| Interruptor | cuerpo 9 × 4 × 3,6 mm | el de tu interruptor deslizante; la ranura de la palanca es de 3,6 × 1,8 mm |
| Potenciómetro | deslizante de bajo perfil, ~9 × 17 × 4,5 mm, recorrido ~12 mm | solo hay ranura de 1,8 × 13,8 mm (la original): el potenciómetro se pega por detrás; mide el tuyo |
| Pulsadores | táctiles de 6 × 6 mm, cuerpo de 3,5 mm | el agujero de 4,8 mm es el de la funda original |

> **Aún más pequeña:** el OLED y la batería mandan en el tamaño. Un **Wemos D1 mini** (34 × 26 mm) debería servir con este firmware (los GPIO de
> D0, D1, D2, D3, D4, D8, RX y A0 son los mismos que en el NodeMCU; sin probarlo en la placa) cambiando solo la placa en `platformio.ini`
> y la entrada `mcu` del generador; el ahorro real sería de pocos milímetros.
