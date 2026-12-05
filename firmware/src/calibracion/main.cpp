/*
 * calibracion — calibra el servo de ROTACIÓN CONTINUA (360°) sobre la perilla,
 * SIN topes físicos. Monitor serie a 115200 (en PlatformIO: pio device monitor).
 *
 * Un servo de 360° no sabe dónde está: solo gira mientras recibe pulsos.
 * Medimos cuántos milisegundos tarda en llevar la perilla desde la marca de
 * APAGADO hasta cada otra marca. El firmware usará esos tiempos.
 *
 *   pa <us>       pulso para ABRIR (hacia MAX).       Inicial: 1420
 *   pc <us>       pulso para CERRAR (hacia APAGADO).  Inicial: 1580
 *   ps <us>       pulso NEUTRO (parado). Inicial: 1500. Se aplica al momento:
 *                 ajústalo de 5 en 5 hasta que el servo quede quieto.
 *   a <ms>        gira ABRIR durante <ms>   (ej. a 50)
 *   c <ms>        gira CERRAR durante <ms>  (ej. c 50)
 *   cero          la perilla está EXACTAMENTE en APAGADO: posición = 0
 *   g <ESTADO>    guarda la posición actual para PILOTO | BAJO | MEDIO | ALTO
 *   medir         estando en ALTO: cierra sin parar; presiona Enter cuando la
 *                 perilla llegue a APAGADO -> calcula FACTOR_CIERRE
 *   ir <ESTADO>   mueve a un estado con la misma lógica que el firmware
 *   r             recorrido de prueba ida y vuelta (termina en APAGADO)
 *   t             imprime los valores para pegar en include/config.h
 *   p             muestra la posición estimada
 *   f <factor>    fija FACTOR_CIERRE a mano (ej. f 1.00)
 *
 * Si existe include/config.h, al arrancar carga de ahí pulsos, tiempos y factor.
 *
 * El servo se detiene con el pulso NEUTRO, no quitando la señal: muchos MG996R
 * de 360° siguen girando (o reaccionan a ruido) si se quedan sin pulsos.
 */
#include <Arduino.h>

#if __has_include("config.h")
#include "config.h"
#define DESDE_CONFIG 1
#endif
#ifndef PIN_SERVO
#define PIN_SERVO 13
#endif
#ifndef PULSO_PARADO_US
#define PULSO_PARADO_US 1500
#endif

#ifdef DESDE_CONFIG
int pulsoAbrir = PULSO_ABRIR_US, pulsoCerrar = PULSO_CERRAR_US, pulsoParado = PULSO_PARADO_US;
long tabla[5] = {0, T_PILOTO_MS, T_BAJO_MS, T_MEDIO_MS, T_ALTO_MS};  // APAGADO..ALTO
float factorCierre = FACTOR_CIERRE;
#else
int pulsoAbrir = 1420, pulsoCerrar = 1580, pulsoParado = 1500;
long tabla[5] = {0, 0, 0, 0, 0};      // APAGADO, PILOTO, BAJO, MEDIO, ALTO
float factorCierre = 1.0f;
#endif
long pos = 0;                         // ms de "abrir" desde APAGADO
const char* nombres[5] = {"APAGADO", "PILOTO", "BAJO", "MEDIO", "ALTO"};

void pulso(int us) { ledcWrite(PIN_SERVO, ((uint32_t)us * 16383UL) / 20000UL); }
// El LEDC aplica el nuevo ancho al terminar el periodo (20 ms). Si se cambia dos
// veces dentro del mismo periodo, el segundo cambio puede perderse y el servo se
// queda girando. Por eso: giros de al menos 2 periodos y el neutro se reescribe.
void parar() { pulso(pulsoParado); delay(25); pulso(pulsoParado); }

void girar(int us, long ms) {
  if (ms <= 0) return;
  if (ms < 40) ms = 40;                // mínimo 2 periodos del PWM
  pulso(us);
  delay(ms);
  parar();
  delay(150);
}

int indiceEstado(String s) {
  s.toUpperCase();
  for (int i = 0; i < 5; i++) if (s == nombres[i]) return i;
  return -1;
}

void irA(int i) {   // misma lógica que el firmware: movimiento relativo
  long meta = tabla[i];
  if (meta > pos) girar(pulsoAbrir, meta - pos);
  else if (meta < pos) girar(pulsoCerrar, (long)((pos - meta) * factorCierre));
  pos = meta;
  Serial.printf("-> %s (posición %ld ms)\n", nombres[i], pos);
}

void setup() {
  Serial.begin(115200);
  ledcAttach(PIN_SERVO, 50, 14);
  parar();
  delay(800);
  Serial.println("\n=== Calibración del servo 360 (sin topes) ===");
#ifdef DESDE_CONFIG
  Serial.println("Valores cargados de config.h (escribe  t  para verlos). Posición = 0: la perilla debe estar en APAGADO.");
#endif
  Serial.println("0) Servo SIN acoplar: ajusta  ps <us>  hasta que quede quieto.");
  Serial.println("1) Servo SIN acoplar: escribe  a 300  y revisa el sentido de giro.");
  Serial.println("2) Acopla con la perilla EXACTAMENTE en APAGADO y escribe  cero .");
}

void loop() {
  if (!Serial.available()) return;
  String l = Serial.readStringUntil('\n');
  l.trim();
  int sp = l.indexOf(' ');
  String cmd = sp > 0 ? l.substring(0, sp) : l;
  String arg = sp > 0 ? l.substring(sp + 1) : "";
  arg.trim();
  cmd.toLowerCase();

  if (cmd == "pa") { pulsoAbrir = arg.toInt(); Serial.printf("abrir = %d us\n", pulsoAbrir); }
  else if (cmd == "pc") { pulsoCerrar = arg.toInt(); Serial.printf("cerrar = %d us\n", pulsoCerrar); }
  else if (cmd == "ps") { if (arg.length()) pulsoParado = arg.toInt(); parar(); Serial.printf("parado = %d us\n", pulsoParado); }
  else if (cmd == "a") { long ms = arg.toInt(); if (ms > 0 && ms < 40) ms = 40; girar(pulsoAbrir, ms); pos += ms; Serial.printf("posición = %ld ms\n", pos); }
  else if (cmd == "c") { long ms = arg.toInt(); if (ms > 0 && ms < 40) ms = 40; girar(pulsoCerrar, ms); pos -= (long)(ms / factorCierre); Serial.printf("posición = %ld ms\n", pos); }
  else if (cmd == "cero") { pos = 0; Serial.println("posición = 0 (APAGADO)"); }
  else if (cmd == "f") { if (arg.toFloat() > 0) factorCierre = arg.toFloat(); Serial.printf("FACTOR_CIERRE = %.2f\n", factorCierre); }
  else if (cmd == "p") { Serial.printf("posición = %ld ms\n", pos); }
  else if (cmd == "g") {
    int i = indiceEstado(arg);
    if (i >= 1) { tabla[i] = pos; Serial.printf("%s = %ld ms\n", nombres[i], pos); }
    else Serial.println("Usa: g PILOTO | g BAJO | g MEDIO | g ALTO");
  } else if (cmd == "medir") {
    if (pos <= 0) { Serial.println("Primero lleva la perilla a MAX y guarda  g ALTO ."); return; }
    Serial.println("Cerrando... presiona Enter JUSTO cuando la perilla llegue a APAGADO");
    while (Serial.available()) Serial.read();
    unsigned long t0 = millis();
    pulso(pulsoCerrar);
    while (!Serial.available() && millis() - t0 < 15000) delay(1);
    parar();
    unsigned long t = millis() - t0;
    delay(50);
    while (Serial.available()) Serial.read();
    factorCierre = (float)t / pos;
    pos = 0;
    Serial.printf("Tardó %lu ms en cerrar. FACTOR_CIERRE = %.2f\n", t, factorCierre);
    Serial.println("Si la perilla no quedó exacta en APAGADO, ajústala con  a / c  y escribe  cero .");
  } else if (cmd == "ir") {
    int i = indiceEstado(arg);
    if (i >= 0 && (i == 0 || tabla[i] > 0)) irA(i);
    else Serial.println("Estado sin calibrar. Usa  g <ESTADO>  primero.");
  } else if (cmd == "r") {
    int orden[] = {1, 2, 3, 4, 3, 2, 1, 0};
    for (int i : orden) { irA(i); delay(1500); }
  } else if (cmd == "t") {
    Serial.println("\n// ---- Pega esto en include/config.h ----");
    Serial.printf("#define PULSO_ABRIR_US       %d\n", pulsoAbrir);
    Serial.printf("#define PULSO_CERRAR_US      %d\n", pulsoCerrar);
    Serial.printf("#define PULSO_PARADO_US      %d\n", pulsoParado);
    for (int i = 1; i < 5; i++) Serial.printf("#define T_%s_MS%*s%ld\n", nombres[i], 14 - (int)strlen(nombres[i]), "", tabla[i]);
    Serial.printf("#define FACTOR_CIERRE        %.2ff\n", factorCierre);
  } else if (cmd.length()) {
    Serial.println("Comandos: pa, pc, ps, f, a, c, cero, g, medir, ir, r, t, p");
  }
}
