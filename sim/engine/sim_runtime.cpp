// Implementación del "core Arduino" para el host: reloj virtual, planificador
// de eventos de entrada, E/S, aleatorios, Serial y EEPROM respaldada en fichero.
#include <vector>
#include <string>
#include <cstdio>
#include <random>

#include "sim_state.h"
#include "sx127x.h"
#include "air_channel.h"
#include "Arduino.h"
#include "Config.h"
#include "EEPROM.h"
#include "Wire.h"
#include "SPI.h"

// Las macros de Arduino estorban al STL; fuera a partir de aquí.
#undef min
#undef max
#undef abs
#undef constrain

// ---------------------------------------------------------------------------
// Estado del motor
// ---------------------------------------------------------------------------
namespace {
struct Ev { uint32_t t; int kind; int value; };

uint32_t g_now = 0;
long long g_lock = 0;      // reloj comun del modo sincronizado (varios procesos): ms completados
uint32_t g_deadline = 0xFFFFFFFFu;
int  g_pot = 512;
int  g_battRaw = 1023;     // batería "llena" por defecto (canal PIN_VBAT)
bool g_morse = false;
bool g_finish = false;
std::string g_serial;
std::vector<Ev> g_events;
std::mt19937 g_rng(12345u);
// Cada dispositivo simulado (SIM_CHIPID distinto) tiene su propia secuencia aleatoria, como en la
// placa (RNG por hardware): dos equipos arrancados a la vez no deben sortear lo mismo.
const bool g_rngSeeded = [] {
    const char *e = getenv("SIM_CHIPID");
    uint32_t seed = 12345u;
    if (e) seed += (uint32_t)strtoul(e, nullptr, 0) * 7919u;
    // SIM_SEED: otra secuencia aleatoria SIN cambiar la identidad del equipo. Sirve para ejecutar un test con
    // muchas secuencias (retardos de ACK, dispersion de reintentos y balizas) y descubrir los que solo pasan
    // con una combinacion afortunada de tiempos.
    const char *sd = getenv("SIM_SEED");
    if (sd) seed += (uint32_t)strtoul(sd, nullptr, 0) * 104729u;
    g_rng.seed(seed);
    return true;
}();
void (*g_pump)(uint32_t) = nullptr;   // hook del modo interactivo (teclado + render + ritmo)
void (*g_injectHook)(int) = nullptr;  // handler de EV_INJECT (lo fija el runner)

void applyEvent(const Ev &e) {
    switch (e.kind) {
        case sim::EV_POT:    g_pot = e.value; break;
        case sim::EV_MORSE:  g_morse = (e.value != 0); break;
        case sim::EV_FINISH: g_finish = (e.value != 0); break;
        case sim::EV_INJECT: if (g_injectHook) g_injectHook(e.value); break;
        case sim::EV_BATTERY: g_battRaw = e.value; break;
    }
}
} // namespace

namespace sim {

uint32_t now() { return g_now; }
long long lockMs() { return g_lock; }
void setDeadline(uint32_t absMs) { g_deadline = absMs; }
void clearDeadline() { g_deadline = 0xFFFFFFFFu; }
void setPumpHook(void (*fn)(uint32_t)) { g_pump = fn; }
void setInjectHook(void (*fn)(int)) { g_injectHook = fn; }

void scheduleAt(uint32_t absMs, EvKind kind, int value) {
    g_events.push_back(Ev{absMs, (int)kind, value});
}

bool nextEventTime(uint32_t *t) {
    bool any = false; uint32_t best = 0;
    for (const auto &e : g_events) { if (!any || e.t < best) { best = e.t; any = true; } }
    if (any && t) *t = best;
    return any;
}

void applyDue() {
    // aplica todos los eventos con t <= g_now en orden temporal
    while (true) {
        int idx = -1; uint32_t best = 0;
        for (size_t i = 0; i < g_events.size(); ++i)
            if (g_events[i].t <= g_now && (idx < 0 || g_events[i].t < best)) { best = g_events[i].t; idx = (int)i; }
        if (idx < 0) break;
        Ev ev = g_events[idx];                       // se saca de la cola ANTES de aplicarlo: aplicarlo puede llamar a yield()
        g_events.erase(g_events.begin() + idx);      // (p. ej. un calculo de X25519) y volver aqui
        applyEvent(ev);
    }
}

// Mueve el reloj hasta t. En modo sincronizado (varios procesos con el mismo tiempo virtual) lo hace ms a ms y
// en cada uno espera a que los demas procesos hayan llegado tambien (ver air_channel.h).
static void moveClock(uint32_t t) {
    if (!air_lockstep()) { g_now = t; return; }
    while (g_now < t) { g_now++; air_lockstep_tick(++g_lock); }
}

void advance(uint32_t ms) {
    uint32_t target = g_now + ms;
    while (true) {
        int idx = -1; uint32_t best = 0;
        for (size_t i = 0; i < g_events.size(); ++i)
            if (idx < 0 || g_events[i].t < best) { best = g_events[i].t; idx = (int)i; }
        if (idx < 0 || best > target) break;
        moveClock((best < g_now) ? g_now : best);     // los eventos pasados se aplican ya
        Ev ev = g_events[idx];
        g_events.erase(g_events.begin() + idx);
        applyEvent(ev);
        if (g_now > g_deadline) throw Timeout();
    }
    moveClock(target);
    applyDue();
    if (g_now > g_deadline) throw Timeout();
    if (g_pump) g_pump(ms);   // modo interactivo: sondea teclado, redibuja y marca el ritmo
}

void setPot(int v) { g_pot = v < 0 ? 0 : (v > 1023 ? 1023 : v); }
void setMorse(bool down) { g_morse = down; }
void setFinish(bool down) { g_finish = down; }
int  getPot() { return g_pot; }
bool morseDown() { return g_morse; }
bool finishDown() { return g_finish; }
void setBatteryRaw(int raw) { g_battRaw = raw < 0 ? 0 : (raw > 1023 ? 1023 : raw); }
int  getBatteryRaw() { return g_battRaw; }
void resetClock() { g_now = 0; g_events.clear(); g_deadline = 0xFFFFFFFFu; sx::resetWorld(); }

void serialPut(char c) {
    g_serial += c;
    // SIM_TRACE=1: cada linea del puerto serie tambien sale por stderr con su instante virtual (depurar escenas
    // de varios equipos, donde interesa saber CUANDO ocurrio cada cosa). No afecta al log que ven los tests.
    static const bool trace = getenv("SIM_TRACE") != nullptr;
    static bool bol = true;
    if (trace) {
        if (bol) fprintf(stderr, "[%7u] ", (unsigned)g_now);
        fputc(c, stderr);
        bol = (c == '\n');
    }
}
std::string serialLog() { return g_serial; }
void serialClear() { g_serial.clear(); }

} // namespace sim

// ---------------------------------------------------------------------------
// Tiempo (Arduino)
// ---------------------------------------------------------------------------
// SIM_MILLIS0=<n> (decimal o 0x..): desplaza lo que ve el FIRMWARE como millis()/micros() (el reloj interno del simulador, los
// eventos y los tiempos de los scripts no cambian). Sirve para arrancar a pocos segundos del desbordamiento de 32 bits (millis a los
// 49,7 dias, micros a los 71,6 min) o del paso por 2^31, y comprobar que ninguna cuenta de tiempo depende de no haber dado la vuelta.
// Un reinicio en frio (reboot-cold) vuelve a 0, como la placa real.
static uint32_t g_millisOffset = [] {
    const char *e = getenv("SIM_MILLIS0");
    return e ? (uint32_t)strtoul(e, nullptr, 0) : 0u;
}();
namespace sim { void setMillisOffset(uint32_t v) { g_millisOffset = v; } }
unsigned long millis() { return (unsigned long)(uint32_t)(g_now + g_millisOffset); }
// Cada placa real tiene su propio micros() (desde que arranco): dos equipos NO leen el mismo valor. El simulador los
// desfasa por identidad (<1 ms, sin romper micros()/1000 == millis()), asi codigo como randomSeed(analogRead ^ micros())
// no da la misma semilla a dos equipos que entran en un juego en el mismo ms.
static const unsigned long g_microOffset = [] {
    const char *e = getenv("SIM_CHIPID");
    return e ? (unsigned long)((strtoul(e, nullptr, 0) * 7919ul) % 1000ul) : 0ul;
}();
unsigned long micros() { return (unsigned long)(uint32_t)((uint32_t)(g_now + g_millisOffset) * 1000u + (uint32_t)g_microOffset); }
void delay(unsigned long ms) { sim::advance((uint32_t)ms); }
void delayMicroseconds(unsigned int us) { sim::advance(us / 1000u); }
void yield() { sim::applyDue(); }

// ---------------------------------------------------------------------------
// E/S
// ---------------------------------------------------------------------------
void pinMode(uint8_t, uint8_t) {}
void digitalWrite(uint8_t pin, uint8_t val) {
    // Los pines del modulo LoRa los atiende el modelo del chip (NSS = chip select, RST = reinicio)
    if (pin == PIN_LORA_NSS) sx::nssWrite(val != 0);
    else if (pin == PIN_LORA_RST) sx::rstWrite(val != 0);
}
void analogWrite(uint8_t, int) {}

int digitalRead(uint8_t pin) {
    if (pin == PIN_LORA_DIO0) return sx::dio0Level() ? HIGH : LOW;
    if (pin == PIN_MORSE_BUTTON)  return g_morse  ? LOW : HIGH;  // INPUT_PULLUP: pulsado = LOW
    if (pin == PIN_FINISH_BUTTON) return g_finish ? LOW : HIGH;
    return HIGH;
}

int analogRead(uint8_t pin) {
    if (pin == POT_PIN)  return g_pot;
    if (pin == PIN_VBAT) return g_battRaw;   // canal de batería simulado
    return 0;
}

// ---------------------------------------------------------------------------
// Aleatorios
// ---------------------------------------------------------------------------
long random(long howbig) {
    if (howbig <= 0) return 0;
    return (long)(g_rng() % (uint32_t)howbig);
}
long random(long howsmall, long howbig) {
    if (howbig <= howsmall) return howsmall;
    return howsmall + (long)(g_rng() % (uint32_t)(howbig - howsmall));
}
void randomSeed(unsigned long seed) { if (seed) g_rng.seed((uint32_t)seed); }

// ---------------------------------------------------------------------------
// Serial / Wire / SPI globales
// ---------------------------------------------------------------------------
size_t HardwareSerial::write(uint8_t c) { sim::serialPut((char)c); return 1; }
HardwareSerial Serial;
TwoWire Wire;
SPIClass SPI;
uint8_t SPIClass::transfer(uint8_t data) { return sx::spiTransfer(data); }

// ---------------------------------------------------------------------------
// EEPROM respaldada en fichero (persiste el historial entre ejecuciones)
// ---------------------------------------------------------------------------
namespace {
std::string g_eePath = "sim_eeprom.bin";
std::vector<uint8_t> g_ee;
bool g_eeDirty = false;          // como la EEPROM del ESP8266: commit() solo borra/escribe el sector de flash si algun byte CAMBIO
unsigned g_eeCommits = 0;        // borrados de sector de la flash desde que arranco el simulador (la flash aguanta ~10 000-100 000)
}
namespace sim { unsigned eepromCommits() { return g_eeCommits; } }

void EEPROMClass::setBackingFile(const char *path) { g_eePath = path ? path : "sim_eeprom.bin"; }

void EEPROMClass::begin(size_t size) {
    g_ee.assign(size, 0xFF);   // flash sin escribir = 0xFF
    g_eeDirty = false;
    FILE *f = fopen(g_eePath.c_str(), "rb");
    if (f) {
        std::vector<uint8_t> tmp(size);
        size_t n = fread(tmp.data(), 1, size, f);
        for (size_t i = 0; i < n && i < size; ++i) g_ee[i] = tmp[i];
        fclose(f);
    }
}
uint8_t EEPROMClass::read(int address) {
    if (address < 0 || (size_t)address >= g_ee.size()) return 0xFF;
    return g_ee[address];
}
void EEPROMClass::write(int address, uint8_t value) {
    if (address < 0 || (size_t)address >= g_ee.size()) return;
    if (g_ee[address] != value) { g_ee[address] = value; g_eeDirty = true; }
}
bool EEPROMClass::commit() {
    if (!g_eeDirty) return true;       // nada cambio: el core del ESP8266 tampoco toca la flash
    g_eeDirty = false;
    g_eeCommits++;
    if (getenv("SIM_TRACE_EE")) {      // SIM_TRACE_EE=1: que bytes cambio cada commit (para localizar quien desgasta la flash)
        static std::vector<uint8_t> prev;
        FILE *pf = fopen(g_eePath.c_str(), "rb"); std::vector<uint8_t> old(g_ee.size(), 0xFF);
        if (pf) { size_t n = fread(old.data(), 1, old.size(), pf); (void)n; fclose(pf); }
        int lo = -1, hi = -1, cnt = 0;
        for (size_t i = 0; i < g_ee.size(); i++) if (g_ee[i] != old[i]) { if (lo < 0) lo = (int)i; hi = (int)i; cnt++; }
        fprintf(stderr, "[%7u] [EEPROM] commit #%u: %d bytes cambian, direcciones %d..%d\n", (unsigned)g_now, g_eeCommits, cnt, lo, hi);
    }
    FILE *f = fopen(g_eePath.c_str(), "wb");
    if (!f) {
        // Sin fichero no hay persistencia: avisar (una vez) en vez de perder datos en silencio.
        static bool warned = false;
        if (!warned) { fprintf(stderr, "[sim] ERROR: no se puede guardar la EEPROM en %s\n", g_eePath.c_str()); warned = true; }
        return false;
    }
    if (!g_ee.empty()) fwrite(g_ee.data(), 1, g_ee.size(), f);
    fclose(f);
    return true;
}
void EEPROMClass::end() { commit(); }

EEPROMClass EEPROM;
