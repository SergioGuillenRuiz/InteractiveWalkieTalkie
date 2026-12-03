#include <Arduino.h>
#include <math.h>
#include "Config.h"
#include "Display.h"
#include "Anim.h"
#include "States.h"
#include "Inputs.h"

// ============================================================
//  El hipopotamo del menu principal (zona x50..130, y55..130, bajo el cursor).
//  Todas las animaciones son funciones del TIEMPO (millis), no de cuantas vueltas da el bucle: en la placa cada volcado a la
//  OLED cuesta ~46 ms y las escenas llegan al mismo sitio en el mismo instante, solo con menos fotogramas.
//  Devuelven true cuando una escena especial ha terminado (las "normales" siempre false).
// ============================================================

static const int HCX = 96;          // centro horizontal del hipopotamo de reposo
static const int HBASE = 130;       // y de su base
static const unsigned long FRAME_MS = 62;   // ritmo minimo entre fotogramas de las escenas (OLED: ~46 ms por volcado)

static unsigned long s_behaviorAt = 0;      // proximo "numero" espontaneo
static bool s_react = false;                // el cursor se ha movido: saltito de reaccion

void hippoReact() { s_react = true; }

// Un fotograma de una pose: ancho, alto, desplazamiento vertical, desplazamiento horizontal y variante (normal/Inv).
struct HFrame { int8_t w, h, dy, dx; uint8_t v; };

static const HFrame HOP[] = {            // agacharse, saltar (estirado), caer y aplastarse
  {64, 55, 0, 0, 0}, {58, 68, -4, 0, 0}, {60, 64, -12, 0, 0}, {60, 61, -17, 0, 1}, {60, 61, -13, 0, 0},
  {60, 63, -5, 0, 1}, {67, 51, 0, 0, 0}, {62, 58, 0, 0, 1}, {60, 61, 0, 0, 0},
};
static const HFrame WIGGLE[] = {         // temblor de dibujo animado: normal / Inv con medio pixel de vaiven
  {61, 60, 0, -1, 1}, {60, 60, 0, 1, 0}, {61, 60, 0, -1, 1}, {60, 60, 0, 1, 0},
  {62, 60, 0, -1, 1}, {60, 60, 0, 1, 0}, {61, 60, 0, 0, 1}, {60, 60, 0, 0, 0},
};
static const HFrame POP[] = {            // reaccion al cursor: se hincha y se asienta (como el "acercarse" casero)
  {66, 66, 0, 0, 1}, {72, 72, 0, 0, 0}, {69, 68, 0, 0, 1}, {63, 64, 0, 0, 0}, {61, 61, 0, 0, 0},
};
#define N_OF(a) ((int)(sizeof(a) / sizeof((a)[0])))

bool animateHippo() {
  static unsigned long lastFrame = 0;
  static const HFrame *seq = nullptr;
  static int seqLen = 0, seqPos = 0;
  static bool dirty = true;
  static unsigned long breathAt = 0;
  static int breath = 0;

  unsigned long now = millis();
  if (s_behaviorAt == 0) s_behaviorAt = now + 5000UL + (unsigned long)random(0, 4000);

  if (s_react && !seq) { seq = POP; seqLen = N_OF(POP); seqPos = 0; s_react = false; lastFrame = 0; }
  else if (!seq && timeReached(now, s_behaviorAt)) {          // un numerito espontaneo: salto o temblor
    if (random(0, 3) == 0) { seq = WIGGLE; seqLen = N_OF(WIGGLE); }
    else                   { seq = HOP;    seqLen = N_OF(HOP); }
    seqPos = 0; lastFrame = 0;
    s_behaviorAt = now + 7000UL + (unsigned long)random(0, 6000);
  }

  if (seq) {
    if (now - lastFrame < FRAME_MS && lastFrame) return true;
    lastFrame = now;
    const HFrame &f = seq[seqPos];
    Display_eraseKeepCursor(50, 55, 81, 81);
    Anim_hippoSquash(HCX + f.dx, HBASE + f.dy, f.w, f.h, f.v);
    display.display();
    if (++seqPos >= seqLen) { seq = nullptr; dirty = true; breathAt = now; }
    return true;
  }

  // Respirar: 9 fotogramas 60->64->60 a 350 ms (los bitmaps de siempre)
  if (!dirty && now - breathAt < 350UL) return false;
  if (now - breathAt >= 350UL) { breath = (breath + 1) % 9; breathAt = now; dirty = true; }
  if (dirty) {
    static const uint8_t sz[9] = { 60, 61, 62, 63, 64, 63, 62, 61, 60 };
    Display_eraseKeepCursor(50, 55, 81, 81);
    Anim_hippoSquash(HCX, HBASE, sz[breath], sz[breath], 0);
    display.display();
    dirty = false;
  }
  return true;
}

// ------------------------------------------------------------
//  Durmiendo: respira despacio y suben "z" que se hacen grandes, con vaiven, hasta perderse sobre su cabeza.
// ------------------------------------------------------------
bool animateHippoWithZzz() {
  static unsigned long lastFrame = 0;
  static unsigned long bornAt[4] = { 0, 0, 0, 0 };
  static unsigned long lastSpawn = 0;
  const unsigned long LIFE = 2600UL;

  unsigned long now = millis();
  if (now - lastFrame < 80UL) return false;
  lastFrame = now;

  if (now - lastSpawn > 900UL) {
    for (int i = 0; i < 4; i++) if (bornAt[i] == 0 || now - bornAt[i] > LIFE) { bornAt[i] = now; break; }
    lastSpawn = now;
  }

  Display_eraseKeepCursor(50, 55, 81, 81);
  int f = (int)((now / 520UL) % 8);                                  // respiracion lenta
  static const uint8_t sz[8] = { 60, 61, 62, 63, 63, 62, 61, 60 };
  Anim_hippoSquash(HCX, HBASE, sz[f] + 1, sz[f] - 1, 0);

  display.setTextColor(SH110X_WHITE);
  for (int i = 0; i < 4; i++) {
    if (bornAt[i] == 0) continue;
    unsigned long age = now - bornAt[i];
    if (age > LIFE) { bornAt[i] = 0; continue; }
    float p = age / (float)LIFE;
    int y = 82 - (int)(p * 30.0f);                                    // sube hasta y~52
    int x = 76 + (int)(sinf(p * 9.0f) * 6.0f) - (int)(p * 10.0f);   // vaiven y deriva a la izquierda
    display.setTextSize(p < 0.45f ? 1 : 2);
    display.setCursor(x, y);
    display.print(p < 0.45f ? "z" : "Z");
  }
  display.setTextSize(1);
  display.display();
  return false;
}

// ------------------------------------------------------------
//  Llega un mensaje: el hipopotamo asoma, cae un corazon, corre a por el, lo coge y salta de alegria.
// ------------------------------------------------------------
bool animateHippoChasingHeart() {
  static bool running = false;
  static unsigned long t0 = 0, lastFrame = 0;
  unsigned long now = millis();
  if (!running) { running = true; t0 = now; lastFrame = 0; }
  if (lastFrame && now - lastFrame < FRAME_MS) return false;
  lastFrame = now;
  long t = (long)(now - t0);

  // Linea de tiempo (ms): 0-500 asoma | 500-1200 cae el corazon (rebota) | 1200-2000 corre | 2000-2900 salta | 2900-3000 fin
  const int HEART_X = 14, FLOOR = 112, HIP_Y = 88, HIP_X0 = 104;
  int hx, hy, hw = 40, hh = 40;
  int cx = HEART_X, cy = -20;
  bool heart = true;
  bool boil = false;

  if (t < 500) {                                                    // asoma por la derecha
    float e = Ease_outCubic(t / 500.0f);
    hx = Anim_lerp(130, HIP_X0, e); hy = HIP_Y;
    cy = 64;
  } else if (t < 1200) {                                            // cae con rebote
    hx = HIP_X0; hy = HIP_Y;
    float e = Ease_outBounce((t - 500) / 700.0f);
    cy = Anim_lerp(64, FLOOR, e);
  } else if (t < 2000) {                                            // corre con saltitos
    float p = (t - 1200) / 800.0f;
    float e = Ease_inOutQuad(p);
    hx = Anim_lerp(HIP_X0, HEART_X + 6, e);
    hy = HIP_Y - (int)(fabsf(sinf(p * 3.1416f * 5.0f)) * 7.0f);
    cy = FLOOR; boil = true;
  } else if (t < 2900) {                                            // lo coge: tres saltos con aplastamiento y chispas
    float p = (t - 2000) / 900.0f;
    hx = HEART_X + 6;
    float jump = fabsf(sinf(p * 3.1416f * 3.0f));
    hy = HIP_Y - (int)(jump * 24.0f);
    heart = false;
    if (jump < 0.15f) { hw = 46; hh = 34; hy = HIP_Y + 6; }       // aterriza aplastado
    else if (jump > 0.8f) { hw = 36; hh = 44; }                   // arriba, estirado
    cy = FLOOR;
  } else {
    running = false;
    Display_eraseKeepCursor(0, 56, 128, 72);
    display.display();
    return true;
  }

  Display_eraseKeepCursor(0, 56, 128, 72);
  if (heart) drawHeart(cx, cy, SH110X_WHITE);
  int bx = hx + (boil ? ((t / 62) & 1 ? 1 : -1) : 0);
  Anim_blit(hippoBitMap40, 40, 40, bx, hy + (40 - hh), hw, hh);
  if (!heart) {                                                     // corazoncitos y chispas al saltar
    float p = (t - 2000) / 900.0f;
    int ky = 100 - (int)(p * 40.0f);
    drawHeart(HEART_X + 22, ky, SH110X_WHITE);
    if (p > 0.3f) Anim_spark(HEART_X - 4, 96 - (int)(p * 20.0f), 3);
    if (p > 0.55f) drawHeart(HEART_X + 36, ky + 14, SH110X_WHITE);
  }
  display.display();
  return false;
}

// ------------------------------------------------------------
//  Has enviado: el hipopotamo cruza la pantalla a saltitos con un corazon en la boca.
// ------------------------------------------------------------
bool animateHippoGivingHeart() {
  static bool running = false;
  static unsigned long t0 = 0, lastFrame = 0;
  unsigned long now = millis();
  if (!running) { running = true; t0 = now; lastFrame = 0; }
  if (lastFrame && now - lastFrame < FRAME_MS) return false;
  lastFrame = now;
  long t = (long)(now - t0);
  const long DUR = 2600;
  if (t >= DUR) {
    running = false;
    Display_eraseKeepCursor(0, 56, 128, 72);
    display.display();
    return true;
  }
  float p = t / (float)DUR;
  int x = Anim_lerp(104, -46, p);
  float hop = fabsf(sinf(p * 3.1416f * 6.0f));
  int y = 88 - (int)(hop * 16.0f);
  int w = 40, h = 40;
  if (hop < 0.2f)      { w = 45; h = 35; y = 88 + 5; }          // toca el suelo: se aplasta
  else if (hop > 0.85f) { w = 37; h = 43; }                      // en lo alto: se estira
  Display_eraseKeepCursor(0, 56, 128, 72);
  Anim_blit(hippoBitMap40, 40, 40, x, y + (40 - h), w, h);
  drawHeart(x - 3, y + 22 - (int)(hop * 2), SH110X_WHITE);
  display.display();
  return false;
}

// ------------------------------------------------------------
//  El "bonk" casero: tres porrazos con el palo (con su texto) y patas arriba.
// ------------------------------------------------------------
bool animateHippoBonked() {
  static bool running = false;
  static unsigned long t0 = 0, lastFrame = 0;
  unsigned long now = millis();
  if (!running) { running = true; t0 = now; lastFrame = 0; }
  if (lastFrame && now - lastFrame < FRAME_MS) return false;
  lastFrame = now;
  long t = (long)(now - t0);
  const int X = 65, Y = 70;
  const long CYC = 520;                    // un porrazo cada 520 ms
  const long BONKS = 3;
  if (t >= BONKS * CYC + 1700) {
    running = false;
    Display_eraseKeepCursor(0, 56, 128, 72);
    display.display();
    return true;
  }
  Display_eraseKeepCursor(0, 56, 128, 72);
  if (t < BONKS * CYC) {
    long k = t % CYC;
    // 0-300: el palo sube; 300-380: baja de golpe (BONK); 380-520: rebote
    bool hit = k >= 300 && k < 460;
    int swing = k < 300 ? (int)(Ease_outCubic(k / 300.0f) * 14) : (k < 380 ? 14 - (int)(((k - 300) / 80.0f) * 34) : -20 + (int)(((k - 380) / 140.0f) * 20));
    int sx = X - 30, sy = Y + 15 + swing / 2;
    for (int j = 0; j < 4; j++) display.drawLine(sx + j, sy + j, X + 5 + j, Y - 15 + j - swing, SH110X_WHITE);
    int w = hit ? 66 : 60, h = hit ? 52 : 60;                       // el golpe lo aplasta
    Anim_hippoSquash(X + 30 + (hit ? ((k / 40) & 1 ? 2 : -2) : 0), Y + 60, w, h, hit ? 1 : 0);
    if (hit) {
      display.setTextSize(1);
      display.setTextColor(SH110X_WHITE);
      display.setCursor(X + 8, Y - 14); display.print("bonk");
      Anim_spark(X + 2, Y - 2, 4);
    }
  } else {
    // patas arriba con estrellitas
    long k = t - BONKS * CYC;
    float e = Ease_outBounce(k < 600 ? k / 600.0f : 1.0f);
    int y = Anim_lerp(Y - 20, Y, e);
    display.drawBitmap(X, y, hippoBitMapBonked60, 60, 60, SH110X_WHITE);
    Anim_stars(X + 30, Y - 6, 22, (int)(k / 100));
  }
  display.display();
  return false;
}
