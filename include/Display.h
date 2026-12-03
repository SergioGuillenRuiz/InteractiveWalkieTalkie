#ifndef DISPLAY_H
#define DISPLAY_H

#include <Arduino.h>
#include <Wire.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SH110X.h>
#include "Config.h"

// ============================================================
// Configuración de la pantalla
// ============================================================

#define SCREEN_WIDTH        128
#define SCREEN_HEIGHT       128
#define DISPLAY_REFRESH_MS  100

#define TEXT_SMALL 1
#define TEXT_NORMAL 2

// ============================================================
// Variables Globales Accesibles
// ============================================================

extern Adafruit_SH1107 display;
extern const char* nombresMensajes[];
extern const char* nombresJuegos[];

enum HippoAnimation {
  ANIM_NORMAL = 0,        // animateHippo()
  ANIM_SLEEPY = 1,        // animateHippoWithZzz()
  ANIM_CHASING_HEART = 2, // animateHippoChasingHeart()
  ANIM_GIVING_HEART = 3,  // animateHippoGivingHeart()
  ANIM_BONKED = 4,        // animateHippoBonked()
  ANIM_NONE = 5
};

// ============================================================
// Funciones Display
// ============================================================

void Display_begin();

void Display_update();
void Display_clear();
// Volcado a pantalla de los JUEGOS: igual que display.display() pero, si durante la partida ha llegado algun mensaje o
// dibujo nuevo, dibuja encima una insignia (sobre + numero) en la esquina superior derecha. Asi el aviso sale en cada
// fotograma de los juegos que se repintan solos y tambien en las pantallas estaticas (Display_update() lo usa).
void Display_flush();
void GameNotice_begin(int y = 0);   // empieza una partida: aviso activo y a cero; y = altura de la insignia (cada juego elige un hueco libre)
void GameNotice_end();     // termina la partida: ya no se dibuja nada
void GameNotice_add();     // ha llegado un mensaje/dibujo nuevo (solo cuenta con una partida en curso; lo dibuja ya)
int  GameNotice_count();
void Display_setPower(bool on);   // enciende/apaga el panel OLED (ahorro batería)

void Display_centerText(const String &text);

void drawMenu();
void drawInstantMessagesMenu(int seleccion, bool force = false);
void drawGamesMenu(int seleccion, bool force = false);

// Estilo común de menús/pantallas de texto (no vuelcan a pantalla):
void drawTitleBar(const char *title, const char *right = "");   // cabecera: título a la izquierda, info a la derecha y una línea fina
void drawListRow(int y, const String &text, bool selected, bool marker = false);  // fila (selección en píldora; marker = punto de "nuevo")
void Ui_center(const String &s, int y, int size = 1);           // texto centrado en horizontal
// Pista de botón: la tecla en una ficha invertida + su acción (p.ej. "A" "Entrar"). Devuelve el ancho dibujado.
int  Ui_hint(int x, int y, const char *key, const char *label);
// Barra de pistas inferior (línea fina + una o dos pistas): Ui_hintBar("A", "Entrar", "B", "Volver").
void Ui_hintBar(const char *k1, const char *l1, const char *k2 = nullptr, const char *l2 = nullptr);
// Anillos de radar que nacen en (cx,cy), crecen hasta maxR y se desvanecen: animación de "buscando" (se mueve sola con millis()).
void Ui_radar(int cx, int cy, int maxR);
// Lista vertical con la selección en "píldora" que se DESLIZA de una fila a la siguiente (animación breve, atiende la radio).
// rows: texto de cada fila visible (máx. 5), markers: punto de "nuevo" por fila (puede ser null). total/top pintan la barra
// de desplazamiento cuando hay más filas de las que caben. first = primera vez (sin animar).
// hintA / hintB: etiquetas de la barra inferior de pistas ("A" Entrar, "B" Volver); null = sin esa pista (ambas null = sin barra).
void Ui_list(const char *title, const char *right, const String *rows, const bool *markers, int nRows, int sel,
             int total = 0, int top = 0, bool first = false, int y0 = 17, int pitch = 14,
             const char *hintA = nullptr, const char *hintB = nullptr);
// Cuadrícula de iconos 3 columnas con marco que se desliza a la casilla elegida y su nombre debajo (sin solaparse con los vecinos).
void Ui_iconGrid(const char *title, const char *const *names, const unsigned char *const *icons, int n, int sel, bool first);
void moveCursor();
void Display_resetMenuCursor();

void drawMorse(bool force = false);   // pantalla de Morse (solo repinta si cambia algo; force = al entrar)

// Rueda de letras (composer): mensaje en construccion + dial de caracteres.
// finishVerb completa la pista "(manten B = <verbo>)": "enviar" o "guardar".
// maxLen = tope de caracteres (contador de la cabecera); hold = pulsacion larga en curso: 0 ninguna, 1 A muy larga (cancelar todo),
// 2 B larga (enviar/guardar al soltar).
void drawDial(const String &msg, const char *charset, int len, int index, bool force = false, const char *finishVerb = "enviar",
              int maxLen = 60, int hold = 0);

bool animateHippo();
bool animateHippoWithZzz();
bool animateHippoBonked();
bool animateHippoChasingHeart();
bool animateHippoGivingHeart();
void drawHeart(int x, int y, int color);
void drawHeartOutline(int x, int y, int color);
// Barra de estado del IDLE: bateria propia (izq.), y a la derecha presencia (corazon) con la
// bateria del companero a su izquierda (solo si esta en alcance y la ha comunicado).
void drawStatusBar(bool peerOnline, uint8_t battPct, bool battLow,
                   uint8_t peerBatt = 0xFF, bool peerBattLow = false);
// Hora ("HH:MM", o "--:--" si nadie la ha puesto) centrada en la franja de estado.
void drawStatusClock(const char *hhmm);
// Insignia con el nº de mensajes sin leer (9+ si hay más) en la esquina superior derecha del
// icono "Hist" del menú principal. n <= 0 la borra. Idempotente: se llama en cada vuelta.
void drawUnreadBadge(int n);

void updateHippoAnimation();
void hippoReact();                                                   // el hipopótamo da un saltito (el cursor del menú se movió)
void Display_eraseKeepCursor(int x, int y, int w, int h);           // borra una zona de animación sin quitar el cursor del menú
void triggerAnimation(HippoAnimation anim);
void resetAnimationTimer(); 

// ============================================================
// BITMAPS (definidos en src/Bitmaps.cpp)
// ============================================================
extern const unsigned char martilloBitMap[] PROGMEM;
extern const unsigned char flechaBitMap[] PROGMEM;
extern const unsigned char carpetaBitMap[] PROGMEM;
extern const unsigned char hippoBitMap40[] PROGMEM;
extern const unsigned char hippoBitMap60[] PROGMEM;
extern const unsigned char hippoBitMap61[] PROGMEM;
extern const unsigned char hippoBitMap62[] PROGMEM;
extern const unsigned char hippoBitMap63[] PROGMEM;
extern const unsigned char hippoBitMap64[] PROGMEM;
extern const unsigned char hippoBitMap65[] PROGMEM;
extern const unsigned char hippoBitMap70[] PROGMEM;
extern const unsigned char hippoBitMap75[] PROGMEM;
extern const unsigned char hippoBitMap80[] PROGMEM;
extern const unsigned char hippoBitMap81[] PROGMEM;
extern const unsigned char hippoBitMap82[] PROGMEM;
extern const unsigned char hippoBitMap83[] PROGMEM;
extern const unsigned char hippoBitMap84[] PROGMEM;
extern const unsigned char hippoBitMap85[] PROGMEM;
extern const unsigned char hippoBitMap90[] PROGMEM;
extern const unsigned char hippoBitMap95[] PROGMEM;
extern const unsigned char hippoBitMap100[] PROGMEM;
extern const unsigned char hippoBitMap105[] PROGMEM;
extern const unsigned char hippoBitMap110[] PROGMEM;
extern const unsigned char hippoBitMapInv60[] PROGMEM;
extern const unsigned char hippoBitMapInv61[] PROGMEM;
extern const unsigned char hippoBitMapInv62[] PROGMEM;
extern const unsigned char hippoBitMapInv63[] PROGMEM;
extern const unsigned char hippoBitMapInv64[] PROGMEM;
extern const unsigned char hippoBitMapInv65[] PROGMEM;
extern const unsigned char hippoBitMapInv70[] PROGMEM;
extern const unsigned char hippoBitMapInv75[] PROGMEM;
extern const unsigned char hippoBitMapInv80[] PROGMEM;
extern const unsigned char hippoBitMapInv85[] PROGMEM;
extern const unsigned char hippoBitMapInv90[] PROGMEM;
extern const unsigned char hippoBitMapInv95[] PROGMEM;
extern const unsigned char hippoBitMapInv100[] PROGMEM;
extern const unsigned char hippoBitMapInv105[] PROGMEM;
extern const unsigned char hippoBitMapInv110[] PROGMEM;
extern const unsigned char hippoBitMapBonked60[] PROGMEM;
extern const unsigned char iconoCorazon[] PROGMEM;
extern const unsigned char iconoZZZ[] PROGMEM;
extern const unsigned char iconoCaraSeria[] PROGMEM;
extern const unsigned char iconoCaraFeliz[] PROGMEM;
extern const unsigned char iconoHambre[] PROGMEM;
extern const unsigned char iconoMochila[] PROGMEM;
extern const unsigned char iconoTick[] PROGMEM;
extern const unsigned char iconoCruz[] PROGMEM;
extern const unsigned char iconoMando[] PROGMEM;
extern const unsigned char iconoTetris[] PROGMEM;
extern const unsigned char iconoPoker[] PROGMEM;
extern const unsigned char iconoRefill[] PROGMEM;
extern const unsigned char iconoDado[] PROGMEM;
extern const unsigned char iconoRuleta[] PROGMEM;
extern const unsigned char iconoRadar[] PROGMEM;
extern const unsigned char iconoZi[] PROGMEM;       // "Z" en un circulo (mensaje instantaneo "Zi")
extern const unsigned char iconoNour[] PROGMEM;     // "N" en un circulo (mensaje instantaneo "Nour")

#endif
