#ifndef ANIM_H
#define ANIM_H

#include <Arduino.h>
#include "Display.h"

// ============================================================
//  Motor de animacion (estilo "stop-motion" del hipopotamo)
//
//  Las animaciones caseras del hipopotamo (acercarse / alejarse con sprites de 60 a 110 px, parpadeo entre el dibujo
//  normal y el "Inv", el golpe "bonk") tienen gracia porque: cada fotograma es un dibujo distinto, el movimiento va a
//  saltos de tamano/posicion y el ritmo es constante. Este modulo da las piezas para que TODA la interfaz se mueva igual:
//   - todo es dependiente del TIEMPO (no de las vueltas del bucle): si la placa tarda 46 ms en volcar un fotograma a la
//     OLED, el movimiento llega al mismo sitio en el mismo instante, solo con menos fotogramas;
//   - easings (salida suave, rebote, sobrepaso) para anticipar, rebotar y asentarse;
//   - los sprites del hipopotamo se escalan/espejan en el momento (squash & stretch) y alternan normal/Inv.
//  Las esperas siguen atendiendo la radio (backgroundTick), asi que una animacion nunca hace perder un mensaje.
// ============================================================

// --- Easings: t en [0,1] -> [0,1] (outBack y outBounce pueden pasarse un poco de 1: eso es el rebote) ---
float Ease_outCubic(float t);
float Ease_inCubic(float t);
float Ease_inOutQuad(float t);
float Ease_outBack(float t);
float Ease_outBounce(float t);
inline int Anim_lerp(int a, int b, float e) { float v = a + (b - a) * e; return (int)(v + (v >= 0 ? 0.5f : -0.5f)); }

// --- Sprites del hipopotamo ---
// size: lado del cuadrado (60..110; se usa el bitmap de tamano disponible mas cercano). variant 0 = dibujo normal,
// 1 = su pareja "Inv": alternarlos fotograma a fotograma da el temblor de dibujo animado. (x,y) = esquina sup-izq.
int  Anim_snapSize(int size);
void Anim_hippo(int x, int y, int size, int variant = 0);
// Escalado de cualquier bitmap monocromo (vecino mas cercano), con espejo opcional. Solo pinta los 1 (transparente).
void Anim_blit(const unsigned char *bmp, int sw, int sh, int dx, int dy, int dw, int dh,
               bool flip = false, uint16_t color = SH110X_WHITE);
// Hipopotamo con deformacion (squash & stretch): base centrada en (cx, baseY), ancho w y alto h.
void Anim_hippoSquash(int cx, int baseY, int w, int h, int variant = 0, bool flip = false);

// --- Tiempo ---
// Espera ms atendiendo la radio (nunca pierde un mensaje por culpa de una animacion).
void Anim_wait(unsigned long ms);
// true si hay algun boton pulsado (las secuencias largas se pueden saltar).
bool Anim_skip();
// Fotograma: vuelca a la pantalla y espera lo que falte hasta frameMs desde el anterior (ritmo constante).
void Anim_present(unsigned long frameMs);

// --- Piezas sueltas (se dibujan sobre el buffer, sin volcar) ---
void Anim_envelope(int cx, int cy, int w = 18, uint16_t color = SH110X_WHITE);
void Anim_tick(int cx, int cy, int r, float progress, int thick = 3);          // circulo + tick que se dibuja (progress 0..1)
void Anim_spark(int cx, int cy, int r, uint16_t color = SH110X_WHITE);          // chispa de 4 puntas
void Anim_wave(int cx, int cy, int r, int quarter, uint16_t color = SH110X_WHITE);  // arco de "radio" (quarter: 0 der., 1 arriba, 2 izq., 3 abajo)
void Anim_bubble(int x, int y, int w, int h, const char *text);                  // globo de dialogo
void Anim_stars(int cx, int cy, int r, int phase);                              // estrellitas girando (golpe)

// --- Transiciones y secuencias ---
// Desvanecido punteado de lo que haya en pantalla (4 pasos).
void Anim_fadeOut();
// Cambio de pantalla: desvanece lo que hay, borra y espera a soltar los botones. Sustituye a "Display_clear(); menuTransitionDelay();".
void Ui_transition();
// Secuencia de arranque: el hipopotamo se acerca (sprites 60..110 alternando normal/Inv), dice "Muacky :)" y se aleja hasta
// su sitio de reposo del menu. Cualquier boton la salta. (En la placa se ejecuta al encender; en el simulador, con el comando "splash".)
void Anim_bootSplash();

// --- Pantalla de resultado de envio (States.cpp decide la fase; aqui se dibuja y anima) ---
//   fase 0 = enviado, esperando confirmacion; 1 = entregado; 2 = sin confirmar
//   again = true: la pantalla ofrece "A otro / B menu" (texto, rueda, frase...); false: solo "B menu" (cualquier boton sale; el dibujo).
void ResultAnim_start(const String &msg, bool again = true);   // escena de salida del mensaje (el hipopotamo lo lanza) y fase 0
void ResultAnim_phase(int phase);                         // pasa a la fase 1 o 2 (con su pequena escena)
void ResultAnim_tick();                                   // un fotograma de la animacion de espera de la fase actual (no bloquea)
void ResultAnim_fail(const char *title, const char *sub, bool again = true);   // "Cancelado" / "Error": hipopotamo patas arriba

#endif
