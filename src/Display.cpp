#include <Arduino.h>
#include "Config.h"
#include "Display.h"
#include "Morse.h"
#include "States.h"
#include "Inputs.h"
#include "Anim.h"


const char* nombresJuegos[6] = {
  "Tetris Coop", "Poker", "RefillGame", "Choose4Me", "HippoRadar", "3 en raya"
};

const unsigned char* iconosJuegos[6] = {
  iconoTetris, iconoPoker, iconoRefill, iconoDado, iconoRadar, iconoCruz
};

const char* nombresMensajes[8] = {
  "cansada", "hambrienta", "meh", "kissy",
  "happy", "busy busy", "Zi", "Nour"
};

const unsigned char* iconosMensajes[8] = {
  iconoZZZ, iconoHambre, iconoCaraSeria, iconoCorazon,
  iconoCaraFeliz, iconoMochila, iconoZi, iconoNour
};

// -----------------------------------------------------------------------------
// Instancia del display
// -----------------------------------------------------------------------------
Adafruit_SH1107 display = Adafruit_SH1107(SCREEN_WIDTH, SCREEN_HEIGHT, &Wire);

// Variables internas
static unsigned long lastUpdate = 0;

// Posición previa del cursor del menú principal (compartida entre drawMenu y
// moveCursor para poder forzar su redibujado al re-entrar al menú).
static int menuCursorLastX = -1;

// Triangulo del cursor del menu principal (y=49..55, justo bajo el texto de los
// iconos). Las animaciones del hipopotamo borran rectangulos que invaden esa
// franja y un Display_clear() la borra entera: por eso el cursor se REPINTA en
// cada vuelta (restoreMenuCursor, idempotente) y todo borrado de la zona de
// animaciones pasa por eraseKeepCursor(), que lo restaura antes de volcar.
static void paintMenuCursor(int x, uint16_t color) {
  display.fillTriangle(x, 49, x - 3, 55, x + 3, 55, color);
}
static void restoreMenuCursor() {
  if (menuCursorLastX >= 0) paintMenuCursor(menuCursorLastX, SH110X_WHITE);
}
static void eraseKeepCursor(int x, int y, int w, int h) {
  display.fillRect(x, y, w, h, SH110X_BLACK);
  restoreMenuCursor();
}

//Variables de gestión de animaciones
static HippoAnimation currentAnimation = ANIM_NORMAL;
static HippoAnimation forcedAnimation = ANIM_NONE;
static unsigned long animationStartTime = 0;
static bool animationLock = false;

// -----------------------------------------------------------------------------
// Inicialización del display
// -----------------------------------------------------------------------------
void Display_begin(){

  Wire.begin(OLED_SDA, OLED_SCL);
  if(!display.begin(0x3C)) {
    Serial.println("[Display] ERROR: No se encuentra la pantalla OLED");
    Serial.println("[Display] Revisa las conexiones y la dirección I2C");
  }    
  Serial.println("[Display]  OK: Módulo OLED inicializado correctamente");
  display.clearDisplay();
 
}


// -----------------------------------------------------------------------------
// Mostrar texto centrado en pantalla
// -----------------------------------------------------------------------------

void Display_centerText(const String &text) {
  display.clearDisplay();
  display.setTextSize(TEXT_NORMAL);

  int16_t x1, y1;
  uint16_t w, h;
  display.getTextBounds(text.c_str(), 0, 0, &x1, &y1, &w, &h);

  int16_t x = (SCREEN_WIDTH - w) / 2;
  int16_t y = (SCREEN_HEIGHT - h) / 2;

  display.setCursor(x, y);
  display.setTextColor(SH110X_WHITE);
  display.print(text);
  display.display();
}

// -----------------------------------------------------------------------------
// Refresco periódico (por si hay animaciones o indicadores activos)
// -----------------------------------------------------------------------------
static bool s_panelOn = true;

void Display_update() {
  if (!s_panelOn) return;   // panel apagado (suspensión): no malgastar el bus I2C
  unsigned long now = millis();
  if (now - lastUpdate >= DISPLAY_REFRESH_MS) {
    lastUpdate = now;
    Display_flush();     // volcado periódico (las funciones de dibujo ya
                         // refrescan al cambiar su contenido)
  }
}

// -----------------------------------------------------------------------------
// Aviso de mensaje nuevo DENTRO de un juego: insignia en la esquina superior derecha (sobre + numero de mensajes
// llegados desde que empezo la partida). Se dibuja en cada volcado, sobre el fotograma del juego.
// -----------------------------------------------------------------------------
static int  s_gameNotices = 0;
static bool s_gameActive  = false;
static int  s_noticeY     = 0;

static void drawNoticeBadge() {
  const int w = 28, h = 11, x = SCREEN_WIDTH - w, y = s_noticeY;
  display.fillRect(x, y, w, h, SH110X_BLACK);
  display.drawRect(x, y, w, h, SH110X_WHITE);
  const int ex = x + 4, ey = y + 2;                      // sobre: 9x7 con la solapa
  display.drawRect(ex, ey, 9, 7, SH110X_WHITE);
  display.drawLine(ex, ey, ex + 4, ey + 3, SH110X_WHITE);
  display.drawLine(ex + 8, ey, ex + 4, ey + 3, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(x + 15, y + 2);
  if (s_gameNotices > 9) display.print("9+"); else display.print(s_gameNotices);
}

void Display_flush() {
  if (s_gameActive && s_gameNotices > 0) drawNoticeBadge();
  display.display();
}

void GameNotice_begin(int y) { s_gameActive = true; s_gameNotices = 0; s_noticeY = y; }
void GameNotice_end()   { s_gameActive = false; }
int  GameNotice_count() { return s_gameNotices; }
void GameNotice_add() {
  if (!s_gameActive) return;
  if (s_gameNotices < 99) s_gameNotices++;
  if (s_panelOn) Display_flush();                        // ya: las pantallas estaticas no se repintan solas
}

// -----------------------------------------------------------------------------
// Limpieza completa de pantalla
// -----------------------------------------------------------------------------
void Display_clear() {
  display.clearDisplay();
  display.display();
}

// -----------------------------------------------------------------------------
// Encendido/apagado del panel OLED (DISPLAYOFF apaga el charge-pump del panel,
// reduciendo el consumo durante la suspensión).
// -----------------------------------------------------------------------------
void Display_setPower(bool on) {
  s_panelOn = on;
  display.oled_command(on ? SH110X_DISPLAYON : SH110X_DISPLAYOFF);
}

// -----------------------------------------------------------------------------
// BLOQUE DE FUNCIONES DE DIBUJADO Y ANIMACIÓN
// -----------------------------------------------------------------------------

void drawMenu(){
  // Texto Enviar mensaje
  display.setCursor(15, 40);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.print("Env");
  // Texto Historial de mensajes
  display.setCursor(57, 40);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.print("Hist");
  // Texto Juegos
  display.setCursor(97, 40);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.print("Jueg");
  //Iconos (Y=8: deja libre la franja superior Y=0..7 para la barra de estado)
  display.drawBitmap(3, 8, flechaBitMap, 40, 30, SH110X_WHITE);
  display.drawBitmap(48, 8, carpetaBitMap, 40, 30, SH110X_WHITE);
  display.drawBitmap(88, 8, iconoMando, 40, 30, SH110X_WHITE);

  // No se vuelca aquí: el volcado a pantalla lo hacen moveCursor() y
  // Display_update(). Así el menú se redibuja en el buffer en cada iteración
  // (reparando lo que pinten las animaciones) sin saturar el bus I2C.
}

// Fuerza que el siguiente moveCursor() repinte el cursor del menú principal
// (necesario al (re)entrar al IDLE, tras un Display_clear()).
void Display_resetMenuCursor() {
  menuCursorLastX = -1;
}

// ------------------------------------------------------------
//  Estilo común de las pantallas (minimalista): cabecera con el título a la izquierda y una línea fina, listas con la
//  selección en "píldora", cuadrículas de iconos con una casilla invertida y barra inferior de pistas de botones.
//  Salvo Ui_list/Ui_iconGrid (que animan el movimiento de la selección y vuelcan ellas), NO vuelcan a pantalla.
// ------------------------------------------------------------

// Borrado de la zona de animaciones que respeta el triángulo del cursor del menú (ver arriba).
void Display_eraseKeepCursor(int x, int y, int w, int h) { eraseKeepCursor(x, y, w, h); }

// Cabecera: título a la izquierda, información opcional a la derecha (p.ej. la hora) y una línea fina debajo.
void drawTitleBar(const char *title, const char *right) {
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(4, 2); display.print(title);
  if (right && right[0]) {
    int16_t bx, by; uint16_t bw, bh;
    display.getTextBounds(right, 0, 0, &bx, &by, &bw, &bh);
    display.setCursor(SCREEN_WIDTH - (int)bw - 4, 2); display.print(right);
  }
  display.drawFastHLine(4, 12, SCREEN_WIDTH - 8, SH110X_WHITE);
}

void Ui_center(const String &s, int y, int size) {
  display.setTextSize(size);
  display.setTextColor(SH110X_WHITE);
  int16_t bx, by; uint16_t bw, bh;
  display.getTextBounds(s.c_str(), 0, 0, &bx, &by, &bw, &bh);
  int x = (SCREEN_WIDTH - (int)bw) / 2; if (x < 0) x = 0;
  display.setCursor(x, y);
  display.print(s);
  display.setTextSize(1);
}

int Ui_hint(int x, int y, const char *key, const char *label) {
  display.fillRoundRect(x, y - 1, 9, 9, 2, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_BLACK);
  display.setCursor(x + 2, y); display.print(key);
  display.setTextColor(SH110X_WHITE);
  display.setCursor(x + 12, y); display.print(label);
  return 12 + 6 * (int)strlen(label);
}

void Ui_hintBar(const char *k1, const char *l1, const char *k2, const char *l2) {
  display.drawFastHLine(4, 113, SCREEN_WIDTH - 8, SH110X_WHITE);
  const int y = 117;
  int w1 = 12 + 6 * (int)strlen(l1);
  if (!k2) { Ui_hint((SCREEN_WIDTH - w1) / 2, y, k1, l1); return; }
  int w2 = 12 + 6 * (int)strlen(l2);
  Ui_hint(6, y, k1, l1);
  Ui_hint(SCREEN_WIDTH - 6 - w2, y, k2, l2);
}

// Fila de lista suelta (la usan pantallas con su propio dibujo): la seleccionada, en píldora; el resto, texto plano.
void drawListRow(int y, const String &text, bool selected, bool marker) {
  display.setTextSize(1);
  if (selected) {
    display.fillRoundRect(2, y - 3, SCREEN_WIDTH - 4, 13, 3, SH110X_WHITE);
    display.setTextColor(SH110X_BLACK);
    if (marker) display.fillCircle(6, y + 3, 2, SH110X_BLACK);
  } else {
    display.setTextColor(SH110X_WHITE);
    if (marker) display.fillCircle(6, y + 3, 2, SH110X_WHITE);
  }
  display.setCursor(marker ? 13 : 8, y);
  display.print(text);
  display.setTextColor(SH110X_WHITE);
}

// Rectángulo redondeado (r=3) pintado en XOR: lo que haya debajo se invierte (el texto blanco queda negro sobre blanco). Cada
// píxel se toca UNA vez (las primitivas de Adafruit_GFX solapan columnas y en XOR dejarían huecos).
static void xorPill(int x, int y, int w, int h) {
  static const uint8_t kIn[3] = { 2, 1, 0 };
  for (int j = 0; j < h; j++) {
    int ins = j < 3 ? kIn[j] : (j >= h - 3 ? kIn[h - 1 - j] : 0);
    for (int i = ins; i < w - ins; i++) display.drawPixel(x + i, y + j, SH110X_INVERSE);
  }
}

static int s_pillTop = -1;      // borde superior de la píldora que se ve ahora (para deslizarla desde ahí)

void Ui_list(const char *title, const char *right, const String *rows, const bool *markers, int nRows, int sel,
             int total, int top, bool first, int y0, int pitch, const char *hintA, const char *hintB) {
  if (sel < 0) sel = 0;
  if (sel >= nRows) sel = nRows - 1;
  const int target = y0 + sel * pitch;
  const int from = (first || s_pillTop < 0) ? target : s_pillTop;
  const int frames = (from == target) ? 1 : 3;
  bool anyMarker = false;
  if (markers) for (int i = 0; i < nRows; i++) if (markers[i]) anyMarker = true;
  const bool scroll = total > nRows;
  for (int f = 1; f <= frames; f++) {
    float e = frames == 1 ? 1.0f : Ease_outCubic(f / (float)frames);
    int py = Anim_lerp(from, target, e);
    display.clearDisplay();
    drawTitleBar(title, right);
    display.setTextSize(1);
    display.setTextColor(SH110X_WHITE);
    for (int i = 0; i < nRows; i++) {
      int bt = y0 + i * pitch;
      if (markers && markers[i]) display.fillCircle(6, bt + 6, 2, SH110X_WHITE);
      display.setCursor(anyMarker ? 13 : 8, bt + 3);
      display.print(rows[i]);
    }
    xorPill(2, py, SCREEN_WIDTH - (scroll ? 10 : 4), 13);
    if (hintA && hintB) Ui_hintBar("A", hintA, "B", hintB);
    else if (hintA)     Ui_hintBar("A", hintA);
    else if (hintB)     Ui_hintBar("B", hintB);
    if (scroll) {                                       // barra de desplazamiento: carril fino y asa
      int trackH = nRows * pitch - 1;
      for (int yy = 0; yy < trackH; yy += 2) display.drawPixel(125, y0 + yy, SH110X_WHITE);
      int th = trackH * nRows / total; if (th < 6) th = 6;
      int ty = y0 + ((trackH - th) * top) / (total - nRows);
      display.fillRect(124, ty, 3, th, SH110X_WHITE);
    }
    if (f < frames) Anim_present(32); else display.display();
  }
  s_pillTop = target;
}

static int s_gridSel = -1;

void Ui_iconGrid(const char *title, const char *const *names, const unsigned char *const *icons, int n, int sel, bool first) {
  if (sel < 0) sel = 0;
  if (sel >= n) sel = n - 1;
  const int cols = 3, rows = (n + cols - 1) / cols;
  const int cw = 40, ch = rows <= 2 ? 40 : 32;
  const int gx = (SCREEN_WIDTH - cols * cw) / 2;
  const int gy = rows <= 2 ? 22 : 17;
  const int IC = 22;                                   // lado de los iconos (tools/gen_icons.py)
  const int from = (first || s_gridSel < 0) ? sel : s_gridSel;
  const int frames = (from == sel) ? 1 : 3;
  for (int f = 1; f <= frames; f++) {
    float e = frames == 1 ? 1.0f : Ease_outBack(f / (float)frames);
    int fx = gx + (from % cols) * cw, fy = gy + (from / cols) * ch;
    int tx = gx + (sel % cols) * cw,  ty = gy + (sel / cols) * ch;
    int px = Anim_lerp(fx, tx, e), py = Anim_lerp(fy, ty, e);
    display.clearDisplay();
    drawTitleBar(title);
    // el icono elegido da un saltito al llegar la casilla (como el hipopotamo en hippoReact) y aterriza en el ultimo fotograma
    static const int8_t hop[3] = { -4, -2, 0 };
    for (int i = 0; i < n; i++) {
      int x = gx + (i % cols) * cw + (cw - IC) / 2;
      int y = gy + (i / cols) * ch + (ch - IC) / 2;
      if (i == sel && frames > 1) y += hop[f - 1];
      display.drawBitmap(x, y, icons[i], IC, IC, SH110X_WHITE);
    }
    xorPill(px + 3, py + 3, cw - 6, ch - 6);
    Ui_center(names[sel], 116, 1);
    if (f < frames) Anim_present(32); else display.display();
  }
  s_gridSel = sel;
}

void drawHeart(int x, int y, int color) {
  // Un corazón relleno y bien definido con píxeles
  // Simétrico respecto al eje vertical (columnas j y 9-j): la punta acaba en las
  // dos columnas centrales (4,5) para que en una rejilla par quede centrada.
  static const uint8_t heartBitmap[10][10] = {
    {0, 1, 1, 0, 0, 0, 0, 1, 1, 0},
    {1, 1, 1, 1, 0, 0, 1, 1, 1, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {1, 1, 1, 1, 1, 1, 1, 1, 1, 1},
    {0, 1, 1, 1, 1, 1, 1, 1, 1, 0},
    {0, 0, 1, 1, 1, 1, 1, 1, 0, 0},
    {0, 0, 0, 1, 1, 1, 1, 0, 0, 0},
    {0, 0, 0, 0, 1, 1, 0, 0, 0, 0},
    {0, 0, 0, 0, 0, 0, 0, 0, 0, 0},
  };

  // Dibujar el bitmap del corazón
  for (int i = 0; i < 10; i++) {
    for (int j = 0; j < 10; j++) {
      if (heartBitmap[i][j]) {
        display.drawPixel(x + j - 5, y + i - 5, color);
      }
    }
  }
}

// Corazón HUECO (solo contorno): estado "companero fuera de alcance".
void drawHeartOutline(int x, int y, int color) {
  // Contorno simétrico: los dos lados bajan y se cierran en las columnas 4,5.
  static const uint8_t outline[9][10] = {
    {0,1,1,0,0,0,0,1,1,0},
    {1,0,0,1,0,0,1,0,0,1},
    {1,0,0,0,1,1,0,0,0,1},
    {1,0,0,0,0,0,0,0,0,1},
    {0,1,0,0,0,0,0,0,1,0},
    {0,0,1,0,0,0,0,1,0,0},
    {0,0,0,1,0,0,1,0,0,0},
    {0,0,0,0,1,1,0,0,0,0},
    {0,0,0,0,0,0,0,0,0,0},
  };
  for (int i = 0; i < 9; i++)
    for (int j = 0; j < 10; j++)
      if (outline[i][j]) display.drawPixel(x + j - 5, y + i - 5, color);
}

// Barra de estado del IDLE, toda en la franja superior (Y<8, sobre los iconos del
// menu que arrancan en Y=8 y fuera del area de animaciones): bateria + aviso de
// bateria baja en la esquina IZQUIERDA, presencia (corazon lleno/hueco) en la
// esquina DERECHA (asi no estorba al cursor del menu).
void drawStatusBar(bool peerOnline, uint8_t battPct, bool battLow, uint8_t peerBatt, bool peerBattLow) {
  // --- Bateria + "!" en la esquina superior IZQUIERDA ---
  display.fillRect(0, 0, 26, 8, SH110X_BLACK);
  const int bx = 1, by = 0;
  display.drawRect(bx, by, 12, 7, SH110X_WHITE);
  display.fillRect(bx + 12, by + 2, 2, 3, SH110X_WHITE);   // polo +
  int fill = ((int)battPct * 10) / 100;                    // 0..10 px interiores
  if (fill > 0) display.fillRect(bx + 1, by + 1, fill, 5, SH110X_WHITE);
  if (battLow) {                                           // aviso a la derecha del medidor
    display.setTextSize(1); display.setTextColor(SH110X_WHITE);
    display.setCursor(17, 0); display.print("!");
  }

  // --- Bateria del COMPANERO, a la izquierda del corazon: solo si esta en alcance y
  //     ha comunicado su nivel (0xFF = desconocido). Icono 10x6 + polo (x=102..112)
  //     y "!" a su izquierda si el peer avisa de bateria baja. ---
  display.fillRect(90, 0, 24, 8, SH110X_BLACK);
  if (peerOnline && peerBatt <= 100) {
    const int px = 102;
    display.drawRect(px, 1, 10, 6, SH110X_WHITE);
    display.fillRect(px + 10, 2, 1, 4, SH110X_WHITE);          // polo +
    int pfill = ((int)peerBatt * 8 + 50) / 100;                 // 0..8 px interiores (redondeado)
    if (pfill > 0) display.fillRect(px + 1, 2, pfill, 4, SH110X_WHITE);
    if (peerBattLow) {
      display.setTextSize(1); display.setTextColor(SH110X_WHITE);
      display.setCursor(94, 0); display.print("!");
    }
  }

  // --- Presencia: corazon en la esquina superior DERECHA ---
  display.fillRect(114, 0, 14, 8, SH110X_BLACK);
  if (peerOnline) drawHeart(121, 5, SH110X_WHITE);
  else            drawHeartOutline(121, 5, SH110X_WHITE);
}

// Hora en el centro de la franja de estado (y=0..7), entre la bateria propia (x<=26)
// y la del companero (x>=94).
void drawStatusClock(const char *hhmm) {
  display.fillRect(30, 0, 60, 8, SH110X_BLACK);
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);
  int16_t bx, by; uint16_t bw, bh;
  display.getTextBounds(hhmm, 0, 0, &bx, &by, &bw, &bh);
  display.setCursor((SCREEN_WIDTH - (int)bw) / 2, 0);
  display.print(hhmm);
}

// Insignia de mensajes sin leer sobre el icono "Hist" (x=48..87, y=8..37), alineada a su
// derecha. Si el recuento cambia (o desaparece) se borra la anterior y se repinta el icono.
void drawUnreadBadge(int n) {
  static int shownN = 0, shownW = 0;
  char buf[3];
  int len = 0;
  if (n > 0) {
    if (n > 9) { buf[0] = '9'; buf[1] = '+'; len = 2; } else { buf[0] = (char)('0' + n); len = 1; }
    buf[len] = 0;
  }
  int w = (n > 0) ? 6 * len + 5 : 0;

  if (shownW && (n != shownN)) {           // la insignia anterior ya no vale: borrarla
    display.fillRect(88 - shownW - 1, 7, shownW + 2, 13, SH110X_BLACK);
    display.drawBitmap(48, 8, carpetaBitMap, 40, 30, SH110X_WHITE);   // repintar el icono de debajo
    shownW = 0;
  }
  if (n <= 0) { shownN = 0; return; }

  const int h = 11, x = 88 - w, y = 8;
  display.fillRoundRect(x - 1, y - 1, w + 2, h + 2, 5, SH110X_BLACK);   // contorno: la separa del icono
  display.fillRoundRect(x, y, w, h, 5, SH110X_WHITE);
  display.setTextSize(1);
  display.setTextColor(SH110X_BLACK);
  display.setCursor(x + 3, y + 2);
  display.print(buf);
  display.setTextColor(SH110X_WHITE);
  shownN = n; shownW = w;
}

void moveCursor() {
  static int stableValue = 0;
  static unsigned long lastPotRead = 0;
  const unsigned long POT_READ_INTERVAL = 20;

  // Repintar el cursor en el buffer en CADA vuelta (aunque no se mueva): las
  // animaciones y los borrados de pantalla pueden haberlo quitado. No vuelca.
  restoreMenuCursor();

  unsigned long now = millis();
  if (now - lastPotRead < POT_READ_INTERVAL) {
    return;
  }
  lastPotRead = now;
  
  int raw = analogRead(A0);
  
  static int readings[3] = {0, 0, 0};
  static int readIndex = 0;
  
  readings[readIndex] = raw;
  readIndex = (readIndex + 1) % 3;
  
  int smoothed = (readings[0] + readings[1] + readings[2]) / 3;
  
  // IMPORTANTE: Resetear timer de animación si hay cambio
  if (abs(smoothed - stableValue) > 8) {
    stableValue = smoothed;
    resetAnimationTimer(); // Esta línea es crucial
  }
  
  int cursorX;
  int sel = 0;
  
  if (stableValue < 341) {
    cursorX = 20;  
    sel = 0; 
  } 
  else if (stableValue < 682) {
    cursorX = 68; 
    sel = 1; 
  } 
  else {
    cursorX = 115; 
    sel = 2; 
  }
  
  cursorPos = sel;
  
  if (cursorX != menuCursorLastX) {
    if (menuCursorLastX >= 0) paintMenuCursor(menuCursorLastX, SH110X_BLACK);
    paintMenuCursor(cursorX, SH110X_WHITE);
    display.display();
    if (menuCursorLastX >= 0) hippoReact();     // el hipopotamo reacciona al cambio de opcion (no al repintado inicial)
    menuCursorLastX = cursorX;
  }
}

void drawMorseSuggestion() {
  const int colWidth = 60;
  const int rowHeight = 10;
  const int startX = 0;
  const int startY = 48;
  const int visibleRows = 5;
  const int cols = 2;
  const int itemsPerPage = visibleRows * cols;

  // Filtrar morseTable según el prefijo actual (morsePrefix)
  String filtered[50];
  int filteredCount = 0;

  for (int i = 0; i < morseTableSize; i++) {
    int sep = morseTable[i].indexOf(':');
    if (sep != -1) {
      String code = morseTable[i].substring(sep + 2);  // después de ": "
      if (morsePrefix != "" && code.startsWith(morsePrefix)) {
        filtered[filteredCount++] = morseTable[i];
      }
    }
  }

  if (filteredCount == 0) {
    // Mostrar todo si no hay coincidencias o prefijo vacío
    for (int i = 0; i < morseTableSize; i++) {
      filtered[i] = morseTable[i];
    }
    filteredCount = morseTableSize;
  }

  // Lectura del potenciómetro suavizada
  int potValue = getPotValue(1023);
  int maxOffset = max(0, filteredCount - itemsPerPage);
  int scrollSteps = maxOffset + 1;
  int stepSize = 1024 / scrollSteps;
  int newOffset = constrain(potValue / stepSize, 0, maxOffset);

  if (newOffset != morseScrollOffset || lastMorsePrefix != morsePrefix || mensajeEnviado || mensajeCancelado) {
    morseScrollOffset = newOffset;
    lastMorseScrollOffset = morseScrollOffset;

    // Limpiar solo la zona inferior
    display.fillRect(0, startY, 128, rowHeight * visibleRows, SH110X_BLACK);

    for (int i = 0; i < itemsPerPage; i++) {
      int index = morseScrollOffset + i;
      if (index >= filteredCount) break;

      int row = i / cols;
      int col = i % cols;
      int x = startX + col * colWidth;
      int y = startY + row * rowHeight;

      display.setCursor(x, y);
      display.println(filtered[index]);
    }

    display.display();
		lastMorsePrefix = morsePrefix;
  }
}

void drawMorseTable() {
  const int colWidth = 60;
  const int rowHeight = 10;
  const int startX = 0;
  const int startY = 48;  
  const int morseTableCols = 2;
  const int morseTableVisibleRows = 4;  
  const int morseTableItemsPerPage = morseTableCols * morseTableVisibleRows;

  int potValue = getPotValue(1023);

  // Dividir el rango del potenciómetro en secciones discretas
  int maxOffset = max(0, morseTableSize - morseTableItemsPerPage);
  int scrollSteps = maxOffset + 1;
  int stepSize = 1024 / scrollSteps;
  int newScrollOffset = constrain(potValue / stepSize, 0, maxOffset);

  // Siempre actualizar
  morseScrollOffset = newScrollOffset;

  // Borrar solo el área inferior del listado
  display.fillRect(0, startY, 128, rowHeight * morseTableVisibleRows, SH110X_BLACK);

  // Dibujar nuevas letras/morse
  for (int i = 0; i < morseTableItemsPerPage; i++) {
    int index = morseScrollOffset + i;
    if (index >= morseTableSize) break;

    int row = i / morseTableCols;
    int col = i % morseTableCols;

    int x = startX + col * colWidth;
    int y = startY + row * rowHeight;

    display.setCursor(x, y);
    display.println(morseTable[index]);
  }

  display.display();  // Mostrar los cambios
}

// Rueda de letras: arriba el texto en construccion (con cursor "_"); en el
// centro la letra seleccionada en grande con marco y sus vecinas a los lados;
// abajo las pistas de control. Solo vuelca a la pantalla cuando cambia algo
// (o si force), para no saturar el bus I2C ni parpadear.
void drawDial(const String &msg, const char *charset, int len, int index, bool force, const char *finishVerb) {
  static int         lastIndex = -999;
  static String      lastMsg = String((char)1);   // valor imposible -> primer dibujo
  static const char *lastVerb = nullptr;
  if (!force && index == lastIndex && msg == lastMsg && finishVerb == lastVerb) return;
  lastIndex = index;
  lastMsg = msg;
  lastVerb = finishVerb;

  display.clearDisplay();
  display.setTextColor(SH110X_WHITE);

  // --- Cabecera + mensaje en construccion ---
  drawTitleBar("Escribe");
  display.setTextColor(SH110X_WHITE);
  display.setTextSize(1);

  // Ajuste simple por ancho (21 chars/linea, hasta 4 lineas). Si se pasa,
  // mostramos el final (lo ultimo escrito). El "_" marca donde se escribe.
  const int MAXC = 21;
  const int MAXLINES = 4;
  String body = msg + "_";
  int maxChars = MAXC * MAXLINES;
  if ((int)body.length() > maxChars) body = body.substring(body.length() - maxChars);
  int y = 16;
  for (int i = 0; i < (int)body.length(); i += MAXC) {
    display.setCursor(0, y);
    display.print(body.substring(i, min((int)body.length(), i + MAXC)));
    y += 10;
  }

  // --- Rueda de caracteres ---
  // (espacio se dibuja como "_" para que sea visible)
  const int cy = 74;
  const int cw = 18;                  // ancho de un caracter a tamano 3 (6*3)
  const int cx = (128 - cw) / 2;

  // Vecinas (pequenas) a izquierda y derecha de la central.
  display.setTextSize(1);
  int neigh[4]      = { index - 2, index - 1, index + 1, index + 2 };
  int neighX[4]     = { 20, 38, 84, 102 };
  for (int i = 0; i < 4; i++) {
    int n = ((neigh[i] % len) + len) % len;
    char c = charset[n];
    display.setCursor(neighX[i], cy + 8);
    display.print(c == ' ' ? '_' : c);
  }

  // Letra central grande con marco.
  int ci = ((index % len) + len) % len;
  char cc = charset[ci];
  display.setTextSize(3);
  display.setCursor(cx, cy);
  display.print(cc == ' ' ? '_' : cc);
  display.drawRect(cx - 6, cy - 4, cw + 12, 30, SH110X_WHITE);

  // --- Pistas de control ---
  display.setTextSize(1);
  display.setCursor(0, 110);
  display.print("A:poner  B:borrar");
  display.setCursor(0, 119);
  display.print("(manten B = ");
  display.print(finishVerb);
  display.print(")");

  display.display();
}

void drawMorse() {

  // Limpiar solo la zona superior (la tabla inferior empieza en y=48)
  display.fillRect(0, 0, 128, 46, SH110X_BLACK);

  drawTitleBar("Morse");
  display.setTextSize(1);
  display.setTextColor(SH110X_WHITE);

  // Mensaje en construccion + su codigo Morse
  display.setCursor(0, 17); display.print("Tu: ");    display.print(mensajeAEnviar);
  display.setCursor(0, 29); display.print("Morse: "); display.print(morseCode);
  display.drawFastHLine(0, 44, 128, SH110X_WHITE);

  if (morsePrefix.length() == 0) {
    drawMorseTable();
    lastMorsePrefix = "";
  } else {
    drawMorseSuggestion();
  }

  display.display();
}

// Menús de iconos (Instant y Juegos): cuadrícula de 3 columnas con la casilla elegida invertida, que se desliza de un
// icono al siguiente y muestra el nombre debajo. Solo se repinta cuando cambia la selección (o al forzar al entrar).
void drawInstantMessagesMenu(int seleccion, bool force) {
  static int lastSel = -1;
  if (!force && seleccion == lastSel) return;
  lastSel = seleccion;
  Ui_iconGrid("Instant", nombresMensajes, iconosMensajes, 8, seleccion, force);
}

void drawGamesMenu(int seleccion, bool force) {
  static int lastSel = -1;
  if (!force && seleccion == lastSel) return;
  lastSel = seleccion;
  Ui_iconGrid("Juegos", nombresJuegos, iconosJuegos, 6, seleccion, force);
}

void updateHippoAnimation() {
    static bool wasSleeping = false;
    static bool needsCleanup = false;
    
    // Solo en estado IDLE
    if (mainState != STATE_IDLE) {
        if (currentAnimation != ANIM_NORMAL) {
            needsCleanup = true;
        }
        currentAnimation = ANIM_NORMAL;
        animationLock = false;
        wasSleeping = false;
        return;
    }

    unsigned long now = millis();
    unsigned long inactiveTime = now - lastInteraction;

    // LIMPIAR PANTALLA SI ES NECESARIO
    if (needsCleanup) {
        eraseKeepCursor(0, 56, 128, 72); // Área de animaciones
        display.display();
        needsCleanup = false;
        currentAnimation = ANIM_NORMAL;
    }

    // 1. Animaciones forzadas (máxima prioridad)
    if (forcedAnimation != ANIM_NONE) {
        // Limpiar antes de nueva animación
        eraseKeepCursor(0, 56, 128, 72);
        display.display();
        
        currentAnimation = forcedAnimation;
        animationStartTime = now;
        animationLock = true;
        forcedAnimation = ANIM_NONE;
        wasSleeping = false;
    }

    // 2. Animaciones especiales en curso
    if (animationLock) {
        bool animationFinished = false;
        
        switch (currentAnimation) {
            case ANIM_CHASING_HEART:
                animationFinished = animateHippoChasingHeart();
                break;
            case ANIM_GIVING_HEART:
                animationFinished = animateHippoGivingHeart();
                break;
            case ANIM_BONKED:
                animationFinished = animateHippoBonked();
                break;
            default:
                animationLock = false;
                break;
        }
        
        if (animationFinished) {
            animationLock = false;
            lastInteraction = now;
            currentAnimation = ANIM_NORMAL;
            needsCleanup = true; // Marcar para limpiar pantalla
        }
        return;
    }

    // 3. Lógica de sueño/inactividad
    if (inactiveTime > 20000) {
        if (!wasSleeping) {
            // Limpiar antes de sueño
            eraseKeepCursor(0, 56, 128, 72);
            display.display();
            
            currentAnimation = ANIM_SLEEPY;
            wasSleeping = true;
        }
    } 
    else {
        if (wasSleeping) {
            // Limpiar al salir del sueño
            display.clearDisplay();
            restoreMenuCursor();
            display.display();
            
            currentAnimation = ANIM_NORMAL;
            wasSleeping = false;
        } 
        else if (currentAnimation != ANIM_SLEEPY) {
            currentAnimation = ANIM_NORMAL;
        }
    }

    // 4. EJECUTAR ANIMACIÓN
    switch (currentAnimation) {
        case ANIM_NORMAL:
            animateHippo();
            break;
        case ANIM_SLEEPY:
            animateHippoWithZzz();
            break;
        default:
            animateHippo();
            break;
    }
}

void triggerAnimation(HippoAnimation anim) {
    // Limpiar área de animación antes de nueva animación
    eraseKeepCursor(0, 56, 128, 72);
    display.display();
    
    forcedAnimation = anim;
    animationLock = false;
    lastInteraction = millis(); // Resetear inactividad
}

void resetAnimationTimer() {
    lastInteraction = millis();
    if (currentAnimation == ANIM_SLEEPY) {
        currentAnimation = ANIM_NORMAL;
    }
}
