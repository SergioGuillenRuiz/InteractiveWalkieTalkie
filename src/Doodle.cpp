#include <Arduino.h>
#include <string.h>
#include "Doodle.h"
#include "Display.h"
#include "Inputs.h"
#include "States.h"
#include "Chat.h"
#include "Anim.h"

// ============================================================
//  Lienzo 24x24: editor con pote + 2 botones, y visor de dibujos recibidos
//  (con reapertura desde el Historial).
// ============================================================

static const unsigned long SEND_HOLD_MS = 1500;   // mantener B -> enviar
static const unsigned long A_HOLD_MS    = 300;    // mantener A -> modo "mover en X"
static const unsigned long CANCEL_MS    = 25000;  // inactividad -> descartar
static const unsigned long RESULT_MAX_MS = 30000; // pantalla de resultado sin tocar nada -> volver

// --- Acceso a bits del lienzo (fila = DOODLE_ROWBYTES bytes, MSB primero) ---
static inline bool getPx(const uint8_t *b, int x, int y) {
  return (b[y * DOODLE_ROWBYTES + (x >> 3)] >> (7 - (x & 7))) & 1;
}
static inline void setPx(uint8_t *b, int x, int y) {     // pulsar A: pinta
  b[y * DOODLE_ROWBYTES + (x >> 3)] |= (uint8_t)(1 << (7 - (x & 7)));
}
static inline void clearPx(uint8_t *b, int x, int y) {   // pulsar B: borra
  b[y * DOODLE_ROWBYTES + (x >> 3)] &= (uint8_t)~(1 << (7 - (x & 7)));
}

// --- Dibujado del lienzo (escala 'pitch'; celda 'cell') ---
static void blitCanvas(const uint8_t *b, int ox, int oy, int pitch, int cell) {
  for (int y = 0; y < DOODLE_DIM; y++)
    for (int x = 0; x < DOODLE_DIM; x++)
      if (getPx(b, x, y)) display.fillRect(ox + x * pitch, oy + y * pitch, cell, cell, SH110X_WHITE);
}

void Doodle_draw(const uint8_t *bitmap, int ox, int oy) {
  blitCanvas(bitmap, ox, oy, 4, 4);   // 24x4 = 96 px (sin clear/display)
}

static void drawEditor(const uint8_t *c, int cx, int cy) {
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  drawTitleBar("Dibujo");
  const int ox = 16, oy = 14, pitch = 4, cell = 4;   // 24x4 = 96 px
  blitCanvas(c, ox, oy, pitch, cell);
  display.fillRect(ox + cx * pitch, oy + cy * pitch, cell, cell, SH110X_INVERSE);   // cursor
  display.setCursor(0, 110); display.print("A pinta B borra Pot:Y");
  display.setCursor(0, 119); display.print("A+Pot:X B largo:envia");
  display.display();
}

void startDoodle() {
  uint8_t canvas[DOODLE_BYTES];
  memset(canvas, 0, sizeof(canvas));
  int cursorX = 0, cursorY = 0;
  unsigned long lastInput = millis();
  unsigned long mStart = 0, fStart = 0;
  bool mWas = false, fWas = false, mHold = false, fLong = false;
  int lastX = -1, lastY = -1; bool dirty = true;

  while (isMorsePressed()) { backgroundTick(); delay(10); }   // soltar la A de "entrar"

  while (true) {
    backgroundTick();
    unsigned long now = millis();
    bool mNow = isMorsePressed(), fNow = isFinishPressed();

    // Flancos de pulsacion
    if (mNow && !mWas) { mStart = now; mHold = false; }
    if (fNow && !fWas) { fStart = now; fLong = false; }

    // A mantenida -> modo "mover en X": el pote pasa a controlar la COLUMNA
    if (mNow && !mHold && now - mStart >= A_HOLD_MS) { mHold = true; lastInput = now; }

    // Potenciometro: FILA (Y, sube/baja) por defecto; COLUMNA (X) con A mantenida
    int cell = getPotValue(DOODLE_DIM - 1);
    if (mHold) {
      if (cell != cursorX) { cursorX = cell; lastInput = now; }
    } else if (!mNow) {
      if (cell != cursorY) { cursorY = cell; lastInput = now; }
    }

    // B mantenida -> ENVIAR
    if (fNow && !fLong && now - fStart >= SEND_HOLD_MS) {
      fLong = true;
      Chat_resetPending();
      bool ok = Chat_sendDoodle(canvas);
      unsigned long t0 = millis();
      int phase = 0;
      // Pantalla de resultado (la misma escena animada que la de los mensajes de texto, sin el "A otro"). Se queda
      // hasta pulsar un boton; mientras tanto la radio sigue atendida (llega el ACK, se reintenta...) y se actualiza sola.
      if (ok) ResultAnim_start("(dibujo)", false);
      else    ResultAnim_fail("Error", "no se pudo enviar", false);
      while (isFinishPressed() || isMorsePressed()) { backgroundTick(false); ResultAnim_tick(); delay(10); }   // soltar la B del envio
      while (true) {
        backgroundTick(false);
        unsigned long tn = millis();
        if (ok && phase != 1) {
          if (Chat_awaitingAck() && Chat_delivered()) { phase = 1; ResultAnim_phase(1); }
          else if (phase == 0 && tn - t0 > 3000)       { phase = 2; ResultAnim_phase(2); }
        }
        ResultAnim_tick();
        if (tn - t0 >= RESULT_MIN_MS && (isMorsePressed() || isFinishPressed())) break;
        if (tn - t0 > RESULT_MAX_MS) break;
        delay(10);
      }
      break;
    }

    // Sueltas: pulsar A (corta) PINTA, pulsar B (corta) BORRA
    if (!mNow && mWas) {
      if (!mHold) { setPx(canvas, cursorX, cursorY); lastInput = now; dirty = true; }
      mHold = false;
    }
    if (!fNow && fWas && !fLong) { clearPx(canvas, cursorX, cursorY); lastInput = now; dirty = true; }
    mWas = mNow; fWas = fNow;

    if (now - lastInput > CANCEL_MS) break;   // inactividad -> descartar

    if (dirty || cursorX != lastX || cursorY != lastY) {
      drawEditor(canvas, cursorX, cursorY);
      lastX = cursorX; lastY = cursorY; dirty = false;
    }
    delay(15);
  }

  while (isFinishPressed() || isMorsePressed()) { backgroundTick(); delay(10); }
  mainState = STATE_IDLE;
  Display_clear();
}
