#include <Arduino.h>
#include "Config.h"
#include "Display.h"
#include "MyLora.h"
#include "Morse.h"
#include "States.h"
#include "Historial.h"
#include "Identity.h"
#include "Frasero.h"
#include "Clock.h"
#include "Pairing.h"
#include "Anim.h"
#include "Chat.h"
#include "Diagnostics.h"

#if defined(ESP8266)
#include <ESP8266WiFi.h>
#endif

// ============================================================
// setup
// ============================================================
void setup() {

  Serial.begin(115200);

#if defined(ESP8266)
  // random() reparte los retardos que evitan que dos equipos emitan a la vez (ACK, reintentos, balizas, pausas de
  // escucha-antes-de-hablar). Si arrancara con la misma semilla en todas las placas, dos equipos encendidos a la vez
  // sortearian lo mismo y chocarian siempre: se siembra con el RNG por hardware (el mismo que usa el cifrado) y el
  // identificador del chip.
  randomSeed(RANDOM_REG32 ^ ESP.getChipId());
#endif

#if defined(ESP8266)
  // El proyecto NO usa WiFi, pero el ESP8266 enciende el modem al arrancar
  // (gasta ~decenas de mA para nada). Apagarlo (modo NULL) es el mayor ahorro
  // de batería y no afecta a nada del firmware.
  WiFi.mode(WIFI_OFF);
#endif

  setupPins();

  // En hardware real las globales arrancan en su valor inicial; en el simulador
  // un "reboot" re-llama setup() sin reinicializarlas, así que las fijamos aquí
  // explícitamente para que un reinicio sea fiel: arranca en IDLE y sin temporizadores
  // colgados (si no, tras un reinicio en frío millis()-lastInteraction se desbordaría
  // y entraría en suspensión de inmediato).
  mainState        = STATE_IDLE;
  sendSubState     = SEND_WAIT;
  lastInteraction  = millis();
  lastTimeReceived = millis();   // (para LORA_DEEP_SLEEP: "tiempo sin oir nada" cuenta desde el arranque)
  cursorPos        = 0;
  buttonPressCount = 0;
  firstPressTime   = 0;

  Display_begin();

  History_load();
  Frasero_load();
  Clock_load();          // restaura el epoch persistido (hora compartida)
  Chat_load();           // restaura la outbox (mensajes sin confirmar)
  Pairing_load();        // clave de la pareja (sin ella el equipo no emite: ver Pairing.h)

  Serial.print("[ID] Equipo #"); Serial.println(Device_id());

  Lora_begin();
  Diag_loraBootCheck();   // si el chip LoRa no contesta: explica que revisar (en el simulador siempre contesta)

#if defined(ESP8266)
  // Saludo de arranque: el hipopotamo se acerca, dice "Muacky :)" y se aleja hasta su sitio del menu (cualquier boton lo
  // salta). Solo en la placa: el simulador la lanza con el comando "splash" (los tests arrancan directos al menu).
  Anim_bootSplash();
  lastInteraction = millis();
#endif
}

// ============================================================
// maquina de estados principal
// ============================================================
void loop() {

  backgroundTick();   // recibe mensajes (en todo momento) y refresca pantalla

  switch (mainState) {
    case STATE_IDLE:         handleIdle();        break;
    case STATE_SLEEP:        handleSleep();       break;
    case STATE_HISTORY_MENU: handleHistoryMenu(); break;
    case STATE_GAMES_MENU:   handleGamesMenu();   break;
    case STATE_SEND_MENU:    handleSendMenu();    break;
  }
}
