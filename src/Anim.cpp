#include <Arduino.h>
#include <math.h>
#include "Config.h"
#include "Display.h"
#include "Anim.h"
#include "States.h"
#include "Inputs.h"

// ============================================================
//  Easings
// ============================================================
float Ease_outCubic(float t)  { t = 1.0f - t; return 1.0f - t * t * t; }
float Ease_inCubic(float t)   { return t * t * t; }
float Ease_inOutQuad(float t) { return t < 0.5f ? 2.0f * t * t : 1.0f - 2.0f * (1.0f - t) * (1.0f - t); }
float Ease_outBack(float t) {
  const float c1 = 1.70158f, c3 = c1 + 1.0f;
  t -= 1.0f;
  return 1.0f + c3 * t * t * t + c1 * t * t;
}
float Ease_outBounce(float t) {
  const float n1 = 7.5625f, d1 = 2.75f;
  if (t < 1.0f / d1)        return n1 * t * t;
  else if (t < 2.0f / d1) { t -= 1.5f / d1;   return n1 * t * t + 0.75f; }
  else if (t < 2.5f / d1) { t -= 2.25f / d1;  return n1 * t * t + 0.9375f; }
  t -= 2.625f / d1;                           return n1 * t * t + 0.984375f;
}

// ============================================================
//  Sprites
// ============================================================
struct HippoSprite { uint8_t size; const unsigned char *normal; const unsigned char *inv; };
static const HippoSprite kHippo[] = {
  { 60, hippoBitMap60,  hippoBitMapInv60  }, { 61, hippoBitMap61, hippoBitMapInv61 },
  { 62, hippoBitMap62,  hippoBitMapInv62  }, { 63, hippoBitMap63, hippoBitMapInv63 },
  { 64, hippoBitMap64,  hippoBitMapInv64  }, { 65, hippoBitMap65, hippoBitMapInv65 },
  { 70, hippoBitMap70,  hippoBitMapInv70  }, { 75, hippoBitMap75, hippoBitMapInv75 },
  { 80, hippoBitMap80,  hippoBitMapInv80  }, { 85, hippoBitMap85, hippoBitMapInv85 },
  { 90, hippoBitMap90,  hippoBitMapInv90  }, { 95, hippoBitMap95, hippoBitMapInv95 },
  { 100, hippoBitMap100, hippoBitMapInv100 }, { 105, hippoBitMap105, hippoBitMapInv105 },
  { 110, hippoBitMap110, hippoBitMapInv110 },
};
static const int kHippoN = sizeof(kHippo) / sizeof(kHippo[0]);

static int spriteIndex(int size) {
  int best = 0, bd = 1000;
  for (int i = 0; i < kHippoN; i++) {
    int d = abs((int)kHippo[i].size - size);
    if (d < bd) { bd = d; best = i; }
  }
  return best;
}
int Anim_snapSize(int size) { return kHippo[spriteIndex(size)].size; }

void Anim_hippo(int x, int y, int size, int variant) {
  const HippoSprite &s = kHippo[spriteIndex(size)];
  display.drawBitmap(x, y, variant ? s.inv : s.normal, s.size, s.size, SH110X_WHITE);
}

void Anim_blit(const unsigned char *bmp, int sw, int sh, int dx, int dy, int dw, int dh, bool flip, uint16_t color) {
  if (dw <= 0 || dh <= 0 || sw <= 0 || sh <= 0) return;
  if (dw == sw && dh == sh && !flip) { display.drawBitmap(dx, dy, bmp, sw, sh, color); return; }
  static uint8_t xmap[SCREEN_WIDTH];
  const int w = dw > SCREEN_WIDTH ? SCREEN_WIDTH : dw;
  const int stride = (sw + 7) / 8;
  for (int i = 0; i < w; i++) {
    int sx = (i * sw) / dw;
    xmap[i] = (uint8_t)(flip ? sw - 1 - sx : sx);
  }
  for (int j = 0; j < dh; j++) {
    int y = dy + j;
    if (y < 0 || y >= SCREEN_HEIGHT) continue;
    const unsigned char *row = bmp + ((j * sh) / dh) * stride;
    for (int i = 0; i < w; i++) {
      int x = dx + i;
      if (x < 0 || x >= SCREEN_WIDTH) continue;
      int sx = xmap[i];
      if (pgm_read_byte(row + (sx >> 3)) & (0x80 >> (sx & 7))) display.drawPixel(x, y, color);
    }
  }
}

void Anim_hippoSquash(int cx, int baseY, int w, int h, int variant, bool flip) {
  const HippoSprite &s = kHippo[spriteIndex(w > h ? w : h)];
  Anim_blit(variant ? s.inv : s.normal, s.size, s.size, cx - w / 2, baseY - h, w, h, flip);
}

// ============================================================
//  Tiempo
// ============================================================
void Anim_wait(unsigned long ms) {
  unsigned long t0 = millis();
  for (;;) {
    backgroundTick(false);
    isMorsePressed(); isFinishPressed();   // mantiene fresco el antirrebote: una pulsacion que empieza durante la animacion no se pierde
    yield();
    if (millis() - t0 >= ms) break;
    delay(2);
  }
}

bool Anim_skip() {
  static bool armed = false;            // hay que ver los botones sueltos antes de aceptar una pulsacion (arranque con B mantenido)
  bool down = isMorsePressed() || isFinishPressed();
  if (!down) { armed = true; return false; }
  return armed;
}

static unsigned long s_nextFrame = 0;
void Anim_present(unsigned long frameMs) {
  display.display();
  unsigned long now = millis();
  if (s_nextFrame == 0 || now - s_nextFrame > 1000UL) s_nextFrame = now;     // primer fotograma o tras una pausa larga
  s_nextFrame += frameMs;
  long left = (long)(s_nextFrame - now);
  if (left > 0) Anim_wait((unsigned long)left); else s_nextFrame = now;      // si vamos tarde (OLED lenta), no acumular retraso
}

// ============================================================
//  Piezas sueltas
// ============================================================
void Anim_envelope(int cx, int cy, int w, uint16_t color) {
  int h = (w * 2) / 3;
  int x0 = cx - w / 2, y0 = cy - h / 2;
  display.fillRect(x0, y0, w, h, SH110X_BLACK);
  display.drawRect(x0, y0, w, h, color);
  display.drawLine(x0, y0, cx, y0 + h / 2 + 1, color);
  display.drawLine(x0 + w - 1, y0, cx, y0 + h / 2 + 1, color);
}

void Anim_tick(int cx, int cy, int r, float progress, int thick) {
  if (progress <= 0) return;
  if (progress > 1) progress = 1;
  // Fase 1 (0..0.5): el circulo se cierra; fase 2 (0.5..1): se dibuja el tick.
  float sweep = progress >= 0.5f ? 1.0f : progress * 2.0f;
  int steps = (int)(sweep * 72);
  for (int i = 0; i <= steps; i++) {
    float a = -1.5708f + i * (6.2832f / 72.0f);
    display.drawPixel(cx + (int)lroundf(cosf(a) * r), cy + (int)lroundf(sinf(a) * r), SH110X_WHITE);
  }
  if (progress > 0.5f) {
    float p = (progress - 0.5f) * 2.0f;
    int x0 = cx - (r * 45) / 100, y0 = cy + (r * 5) / 100;
    int x1 = cx - (r * 10) / 100, y1 = cy + (r * 40) / 100;
    int x2 = cx + (r * 50) / 100, y2 = cy - (r * 35) / 100;
    float seg1 = 0.4f;   // el tramo corto ocupa el 40 % del recorrido
    for (int t = 0; t < thick; t++) {
      if (p < seg1) {
        float q = p / seg1;
        display.drawLine(x0, y0 + t, x0 + (int)((x1 - x0) * q), y0 + t + (int)((y1 - y0) * q), SH110X_WHITE);
      } else {
        display.drawLine(x0, y0 + t, x1, y1 + t, SH110X_WHITE);
        float q = (p - seg1) / (1.0f - seg1);
        display.drawLine(x1, y1 + t, x1 + (int)((x2 - x1) * q), y1 + t + (int)((y2 - y1) * q), SH110X_WHITE);
      }
    }
  }
}

void Anim_spark(int cx, int cy, int r, uint16_t color) {
  display.drawFastHLine(cx - r, cy, 2 * r + 1, color);
  display.drawFastVLine(cx, cy - r, 2 * r + 1, color);
  int d = r / 2;
  if (d > 0) {
    display.drawPixel(cx - d, cy - d, color); display.drawPixel(cx + d, cy - d, color);
    display.drawPixel(cx - d, cy + d, color); display.drawPixel(cx + d, cy + d, color);
  }
}

void Anim_wave(int cx, int cy, int r, int corners, uint16_t color) {
  display.drawCircleHelper(cx, cy, r, (uint8_t)corners, color);
}

void Anim_bubble(int x, int y, int w, int h, const char *text) {
  display.fillRoundRect(x, y, w, h, 4, SH110X_BLACK);
  display.drawRoundRect(x, y, w, h, 4, SH110X_WHITE);
  display.fillTriangle(x + w - 14, y + h - 1, x + w - 6, y + h - 1, x + w - 6, y + h + 6, SH110X_BLACK);
  display.drawLine(x + w - 14, y + h - 1, x + w - 6, y + h + 6, SH110X_WHITE);
  display.drawLine(x + w - 6, y + h - 1, x + w - 6, y + h + 6, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  int16_t bx, by; uint16_t bw, bh;
  display.getTextBounds(text, 0, 0, &bx, &by, &bw, &bh);
  display.setCursor(x + (w - (int)bw) / 2, y + (h - 7) / 2);
  display.print(text);
}

void Anim_stars(int cx, int cy, int r, int phase) {
  for (int i = 0; i < 3; i++) {
    float a = (phase + i * 4) * (6.2832f / 12.0f);
    Anim_spark(cx + (int)(cosf(a) * r), cy + (int)(sinf(a) * (r / 3)), 2);
  }
}

// ============================================================
//  Transiciones
// ============================================================
#define FADE_STEP_MS 28
void Anim_fadeOut() {
  static const uint8_t order[4][2] = { {0, 0}, {1, 1}, {1, 0}, {0, 1} };   // 25 % -> 50 % -> 75 % -> 100 % apagado
  for (int s = 0; s < 4; s++) {
    for (int y = order[s][1]; y < SCREEN_HEIGHT; y += 2)
      for (int x = order[s][0]; x < SCREEN_WIDTH; x += 2)
        display.drawPixel(x, y, SH110X_BLACK);
    Anim_present(FADE_STEP_MS);
  }
}

void Ui_transition() {
  Anim_fadeOut();
  Display_clear();
  unsigned long start = millis();
  while (isMorsePressed() || isFinishPressed()) {      // esperar a soltar el boton que provoco el cambio
    if (millis() - start > 1000) break;
    delay(10);
  }
  delay(60);
}

// ============================================================
//  Arranque
// ============================================================
// Posicion del hipopotamo de tamano s en la secuencia de acercamiento: sube en diagonal hacia la esquina (la misma ruta que la
// animacion casera de acercarse: 4 px por cada 5 px de tamano), de modo que a 110 px sale por abajo a la derecha, "encima" del usuario.
static void approachPos(int s, int &x, int &y) { x = 65 - ((s - 60) * 4) / 5; y = 70 - ((s - 60) * 4) / 5; }

void Anim_bootSplash() {
  Anim_skip();                                     // arma el detector de pulsacion
  display.clearDisplay();
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(4, 119); display.print(PROJECT_VERSION);

  // 1) se acerca: cada tamano se ensena con el dibujo normal y con el Inv (el "temblor" de dibujo animado)
  bool skip = false;
  const int sizes[] = { 60, 70, 80, 90, 100, 110 };
  int variant = 0;
  for (int i = 0; i < 6 && !skip; i++) {
    for (int k = 0; k < 2 && !skip; k++) {
      int x, y; approachPos(sizes[i], x, y);
      display.fillRect(0, 14, SCREEN_WIDTH, SCREEN_HEIGHT - 14, SH110X_BLACK);
      Anim_hippo(x, y, sizes[i], variant);
      variant ^= 1;
      Anim_present(90);
      skip = Anim_skip();
    }
  }
  // 2) ya encima: dice "Muacky :)" moviendose
  for (int k = 0; k < 8 && !skip; k++) {
    int x, y; approachPos(110, x, y);
    display.fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT - 12, SH110X_BLACK);
    Anim_hippo(x, y, 110, k & 1);
    int bob = (k & 1) ? 1 : 0;
    Anim_bubble(6, 6 + bob, 66, 17, "Muacky :)");
    Anim_present(110);
    skip = Anim_skip();
  }
  // 3) se aleja hasta su sitio de reposo del menu (65,70)
  const int back[] = { 100, 90, 80, 70, 60 };
  for (int i = 0; i < 5 && !skip; i++) {
    int x, y; approachPos(back[i], x, y);
    display.fillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT - 12, SH110X_BLACK);
    Anim_hippo(x, y, back[i], i & 1);
    Anim_present(70);
    skip = Anim_skip();
  }
  display.clearDisplay();
  display.display();
}

// ============================================================
//  Pantalla de resultado de envio
// ============================================================
static String s_resMsg;
static int    s_resPhase = 0;               // 0 enviado/esperando, 1 entregado, 2 sin confirmar, 3 fallo/cancelado
static unsigned long s_resLast = 0;
static const int HX = 66, HY = 68;          // esquina del hipopotamo del resultado (sprite de 60 px: ocupa x66..126, y68..128)
static const int ENV_X = 30, ENV_Y = 52;    // donde aterriza el sobre

static String clip(const String &m, int n) { return (int)m.length() > n ? m.substring(0, n - 2) + ".." : m; }

static void resHippoBreath(int variantToggleMs = 0) {
  static const uint8_t sz[9] = { 60, 61, 62, 63, 64, 63, 62, 61, 60 };
  unsigned long t = millis();
  int f = (int)((t / 350UL) % 9);
  int v = variantToggleMs ? (int)((t / (unsigned long)variantToggleMs) & 1) : 0;
  display.fillRect(HX - 4, HY - 4, SCREEN_WIDTH - HX + 4, SCREEN_HEIGHT - HY + 4, SH110X_BLACK);
  Anim_hippo(HX, HY, sz[f], v);
}

static bool s_resAgain = true;                // ofrece "A otro" (false: solo "B menu")
static void resHints() {
  if (s_resAgain) Ui_hint(4, 108, "A", "otro");
  Ui_hint(4, 118, "B", "menu");
}

static void resFrameStatic(const char *title) {
  display.clearDisplay();
  drawTitleBar(title);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  Ui_center(clip(s_resMsg, 21), 17, 1);
  resHints();
}

void ResultAnim_start(const String &msg, bool again) {
  s_resMsg = msg;
  s_resAgain = again;
  s_resPhase = 0;
  resFrameStatic("Enviado");
  display.setCursor(4, 84);  display.print("esperando");
  display.setCursor(4, 93);  display.print("confirm...");
  Anim_skip();

  // El hipopotamo se agacha (anticipacion), salta y lanza el sobre, que vuela en arco hasta su sitio y "hace pop".
  const int cx = HX + 30, base = HY + 60;
  struct { int w, h; } crouch[] = { {62, 58}, {66, 52}, {68, 48}, {66, 52} };
  bool skip = false;
  for (int k = 0; k < 4 && !skip; k++) {
    display.fillRect(HX - 6, HY - 10, SCREEN_WIDTH - HX + 6, SCREEN_HEIGHT - HY + 10, SH110X_BLACK);
    Anim_hippoSquash(cx, base, crouch[k].w, crouch[k].h, k & 1);
    Anim_present(75);
    skip = Anim_skip();
  }
  const int FLY = 9;
  for (int k = 0; k < FLY && !skip; k++) {
    float t = (k + 1) / (float)FLY;
    float e = Ease_outCubic(t);
    int ex = Anim_lerp(cx - 8, ENV_X, e);
    int ey = Anim_lerp(HY + 22, ENV_Y, e) - (int)(sinf(t * 3.1416f) * 16);
    display.fillRect(0, 26, HX - 2, 56, SH110X_BLACK);                      // zona del vuelo (sin tocar el texto de estado)
    for (int d = 1; d <= 3; d++) {                                          // estela
      float tt = t - d * 0.09f; if (tt < 0) break;
      float ee = Ease_outCubic(tt);
      display.drawPixel(Anim_lerp(cx - 8, ENV_X, ee), Anim_lerp(HY + 22, ENV_Y, ee) - (int)(sinf(tt * 3.1416f) * 16), SH110X_WHITE);
    }
    Anim_envelope(ex, ey, 18 - (int)(t * 4));
    int hw = 60 + (k < 3 ? 4 : 0), hh = 60 - (k < 3 ? 2 : 0);
    display.fillRect(HX - 6, HY - 10, SCREEN_WIDTH - HX + 6, SCREEN_HEIGHT - HY + 10, SH110X_BLACK);
    Anim_hippoSquash(cx, base, hw, hh, k & 1);
    Anim_present(70);
    skip = Anim_skip();
  }
  for (int k = 0; k < 3 && !skip; k++) {                                    // pop de llegada
    display.fillRect(0, 26, HX - 2, 56, SH110X_BLACK);
    display.drawCircle(ENV_X, ENV_Y, 12 + k * 5, SH110X_WHITE);
    Anim_envelope(ENV_X, ENV_Y, 14);
    Anim_present(70);
    skip = Anim_skip();
  }
  display.fillRect(0, 26, HX - 2, 56, SH110X_BLACK);
  Anim_envelope(ENV_X, ENV_Y, 14);
  resHippoBreath();
  display.display();
  s_resLast = millis();
}

void ResultAnim_phase(int phase) {
  s_resPhase = phase;
  Anim_skip();
  if (phase == 1) {                                                         // ENTREGADO: el tick se dibuja y el hipopotamo celebra
    display.clearDisplay();
    display.setTextColor(SH110X_WHITE);
    Ui_center("Entregado!", 46, 2);
    Ui_center(clip(s_resMsg, 21), 68, 1);
    display.setTextSize(1);
    display.setCursor(4, 84);  display.print("visto por");
    display.setCursor(4, 93);  display.print("el otro");
    resHints();
    bool skip = false;
    for (int k = 0; k <= 5 && !skip; k++) {                                 // tick: circulo y marca
      display.fillRect(40, 4, 48, 36, SH110X_BLACK);
      Anim_tick(64, 22, 14, k / 5.0f);
      resHippoBreath();
      Anim_present(80);
      skip = Anim_skip();
    }
    const int cx = HX + 30, base = HY + 60;
    const int pop[] = { 62, 68, 74, 68, 62, 66, 62 };                       // el hipopotamo se hincha de alegria
    for (int k = 0; k < 7 && !skip; k++) {
      display.fillRect(HX - 12, HY - 16, SCREEN_WIDTH - HX + 12, SCREEN_HEIGHT - HY + 16, SH110X_BLACK);
      int w = pop[k], h = 120 - pop[k] > 62 ? 62 : 120 - pop[k] + 2;
      if (k == 2) { w = 70; h = 58; }
      Anim_hippoSquash(cx, base, pop[k], pop[k] > 62 ? 64 - (pop[k] - 62) / 3 : 60, k & 1);
      int hy = HY + 8 - (k >= 1 && k <= 3 ? k * 4 : 0);
      if (k >= 2) drawHeart(HX + 2 + k * 3, hy - k * 3, SH110X_WHITE);
      if (k >= 3) Anim_spark(HX + 52, HY + 4 + k, 3);
      (void)w; (void)h;
      Anim_present(80);
      skip = Anim_skip();
    }
    s_resLast = 0;
  } else if (phase == 2) {                                                  // SIN CONFIRMAR: el hipopotamo espera con cara de "?"
    resFrameStatic("Enviado");
    display.setCursor(4, 61);  display.print("(sin confirmar)");           // una linea ancha: encima de la cabeza del hipopotamo
    display.setCursor(4, 84);  display.print("reintenta");
    display.setCursor(4, 93);  display.print("solo");
    Anim_envelope(ENV_X, ENV_Y, 14);
    resHippoBreath(250);
    display.display();
    s_resLast = millis();
  }
}

void ResultAnim_tick() {
  unsigned long now = millis();
  if (s_resLast && now - s_resLast < 130UL) return;
  s_resLast = now;
  int f = (int)((now / 130UL) % 4);
  if (s_resPhase == 0) {                                                    // esperando: ondas de radio salen del sobre
    display.fillRect(0, 26, HX - 2, 56, SH110X_BLACK);
    Anim_envelope(ENV_X, ENV_Y, 14);
    for (int i = 0; i < 3; i++) {
      int r = 12 + ((f + i) % 4) * 5;
      if ((f + i) % 4 != 3) { Anim_wave(ENV_X, ENV_Y, r, 2 | 1, SH110X_WHITE); }
    }
    resHippoBreath();
    display.display();
  } else if (s_resPhase == 1) {                                             // entregado: un corazon sube de vez en cuando
    resHippoBreath(0);
    int hf = (int)((now / 130UL) % 12);
    if (hf < 8) drawHeart(HX + 8 + (hf % 2) * 3, HY + 6 - hf * 4, SH110X_WHITE);
    display.display();
  } else if (s_resPhase == 2) {                                             // sin confirmar: puntos suspensivos y el hipopotamo mira de lado
    display.fillRect(0, 26, HX - 2, 33, SH110X_BLACK);
    Anim_envelope(ENV_X, ENV_Y, 14);
    for (int i = 0; i < 3; i++) if (i <= f % 4) display.fillRect(ENV_X + 12 + i * 5, ENV_Y + 4, 2, 2, SH110X_WHITE);
    resHippoBreath(250);
    display.display();
  } else if (s_resPhase == 3) {                                             // fallo / cancelado: estrellitas girando sobre el hipopotamo
    display.fillRect(HX - 10, 26, 70, 40, SH110X_BLACK);
    Anim_stars(HX + 30, 40, 24, (int)((now / 110UL) % 12));
    display.display();
  }
}

void ResultAnim_fail(const char *title, const char *sub, bool again) {
  s_resAgain = again;
  s_resPhase = 3;
  s_resMsg = "";
  Anim_skip();
  display.clearDisplay();
  drawTitleBar(title);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(4, 84);  display.print(sub);
  resHints();
  // El hipopotamo cae desde arriba con rebote y se queda patas arriba.
  bool skip = false;
  const int N = 9;
  for (int k = 0; k <= N && !skip; k++) {
    float e = Ease_outBounce(k / (float)N);
    int y = Anim_lerp(-50, HY - 6, e);
    display.fillRect(HX - 8, 14, SCREEN_WIDTH - HX + 8, SCREEN_HEIGHT - 14, SH110X_BLACK);
    display.drawBitmap(HX, y, hippoBitMapBonked60, 60, 60, SH110X_WHITE);
    Anim_present(65);
    skip = Anim_skip();
  }
  display.fillRect(HX - 8, 14, SCREEN_WIDTH - HX + 8, SCREEN_HEIGHT - 14, SH110X_BLACK);
  display.drawBitmap(HX, HY - 6, hippoBitMapBonked60, 60, 60, SH110X_WHITE);
  display.display();
  s_resLast = millis();
}
