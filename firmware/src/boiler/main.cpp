#include <Arduino.h>
/*
 * =====================================================================
 *  Sistema IoT de control remoto y monitoreo de un calentador de gas LP
 *  Firmware del prototipo — ESP32 DevKit V1
 *
 *  PROTOTIPO ACADÉMICO. No es un producto certificado ni sustituye a un
 *  detector de gas certificado. Probar solo con la válvula de
 *  demostración, sin gas conectado.
 *
 *  Principio de seguridad (máquina de estados):
 *    APAGADO -> PILOTO -> BAJO -> MEDIO -> ALTO
 *    - Entre PILOTO, BAJO, MEDIO y ALTO: permitido en ambos sentidos.
 *    - Hacia APAGADO desde cualquier estado: siempre permitido.
 *    - Desde APAGADO hacia cualquier otro: PROHIBIDO a distancia.
 *      Solo se sale de APAGADO registrando el piloto en el propio
 *      dispositivo: mantener 3 s el botón BOOT de la placa ESP32, o el
 *      comando "piloto" en la consola serial (cable USB).
 *    - Alerta de gas => APAGADO automático, sin esperar al usuario.
 *
 *  Arquitectura interna:
 *    - tareaSeguridad (FreeRTOS, prioridad alta): servo, sensor,
 *      rutinas y TODAS las transiciones. No depende de la red.
 *    - loop(): WiFi, NTP, MQTT/TLS, HTTPS de eventos, consola serial.
 *      Se comunica con la tarea de seguridad solo mediante colas.
 *
 *  Servo de ROTACIÓN CONTINUA (MG996R 360°): no se le puede pedir un ángulo.
 *  La posición se estima por TIEMPO de giro, medido desde la marca de
 *  APAGADO. No usa topes físicos: la estimación se calibra al inicio y el
 *  error crece con cada movimiento. Pensado para una demostración corta.
 *
 *  Requiere: núcleo "esp32" de Espressif 3.x, PubSubClient, ArduinoJson 7.
 * =====================================================================
 */
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <Preferences.h>
#include <time.h>
#include <esp_system.h>

#include "config.h"
#include "certificados.h"

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
#error "Instala el núcleo esp32 de Espressif versión 3.x (Herramientas > Placa > Gestor de tarjetas)."
#endif

// =====================================================================
//  Estados y orígenes
// =====================================================================
enum Estado : uint8_t { APAGADO = 0, PILOTO, BAJO, MEDIO, ALTO, NUM_ESTADOS };
static const char* const NOMBRE_ESTADO[NUM_ESTADOS] = {"APAGADO", "PILOTO", "BAJO", "MEDIO", "ALTO"};
// Milisegundos de giro en sentido "abrir" desde la marca de APAGADO.
static const uint32_t TIEMPO_ESTADO[NUM_ESTADOS] = {
  0, T_PILOTO_MS, T_BAJO_MS, T_MEDIO_MS, T_ALTO_MS};

enum Origen : uint8_t { ORIGEN_WEB = 0, ORIGEN_RUTINA, ORIGEN_AUTOMATICO, ORIGEN_LOCAL, ORIGEN_SISTEMA };
static const char* const NOMBRE_ORIGEN[] = {"web", "rutina", "automatico", "local", "sistema"};

enum FaseSensor : uint8_t { SENSOR_CALENTANDO = 0, SENSOR_CALIBRANDO, SENSOR_LISTO, SENSOR_FALLA };
static const char* const NOMBRE_FASE[] = {"calentando", "calibrando", "listo", "falla"};

int estadoDesdeTexto(const char* s) {
  if (!s) return -1;
  for (int i = 0; i < NUM_ESTADOS; i++)
    if (strcasecmp(s, NOMBRE_ESTADO[i]) == 0) return i;
  return -1;
}

// =====================================================================
//  Estructuras compartidas entre tareas
// =====================================================================
enum TipoComando : uint8_t {
  CMD_CAMBIAR = 0,      // ir a un estado (las reglas deciden)
  CMD_CONFIRMAR,        // tras reinicio: confirmar el estado guardado
  CMD_RECONOCER,        // reconocer la alerta de gas
  CMD_SIMULAR_FUGA,     // demostración: dispara la cadena de alerta
  CMD_RECALIBRAR,       // nueva línea base del sensor
  CMD_PILOTO_MANUAL     // SOLO local: el piloto se encendió a mano
};

struct Comando {
  TipoComando tipo;
  int8_t estado;
  Origen origen;
  char id[40];
};

struct Respuesta {
  char id[40];
  bool ok;
  char motivo[48];
};

struct Evento {
  char json[320];
};

struct Instantanea {            // lo que se publica como estado
  Estado estado;
  bool confirmado;
  bool alerta;
  bool alertaSimulada;
  FaseSensor fase;
  float ratio;
  uint32_t mvSensor;
  uint32_t lineaBase;
  uint32_t version;             // cambia en cada modificación
};

#define MAX_RUTINAS 16
struct Rutina {
  uint8_t hora, minuto, dias;   // dias: bit0 = domingo ... bit6 = sábado
  int8_t estado;
};

// ---------------- Globales compartidas (protegidas por mutex) -------
static SemaphoreHandle_t mtx;
static Instantanea g;                         // escrita SOLO por tareaSeguridad
static Rutina rutinas[MAX_RUTINAS];
static uint8_t numRutinas = 0;
static uint32_t versionRutinas = 0;

static QueueHandle_t colaComandos;            // loop -> seguridad
static QueueHandle_t colaRespuestas;          // seguridad -> loop
static QueueHandle_t colaEventos;             // ambos -> loop (HTTPS)
static volatile uint32_t eventosPerdidos = 0;

// ---------------- Red ----------------
static WiFiClientSecure tlsMqtt;
static WiFiClientSecure tlsHttps;
static PubSubClient mqtt(tlsMqtt);
static String tEstado, tConexion, tComando, tRutinas, tRespuesta;

static Preferences nvsEstado;    // usada solo en tareaSeguridad (tras setup)
static Preferences nvsRutinas;   // usada solo en loop (tras setup)

// =====================================================================
//  Utilidades
// =====================================================================
bool relojSincronizado() { return time(nullptr) > 1700000000; }

void bloquear()   { xSemaphoreTake(mtx, portMAX_DELAY); }
void desbloquear(){ xSemaphoreGive(mtx); }

// Encola un evento para el historial. Si la cola está llena descarta el
// más viejo (se reporta cuántos se perdieron).
void encolarEvento(JsonDocument& doc) {
  doc["ts"] = relojSincronizado() ? (uint32_t)time(nullptr) : 0;
  doc["uptime_s"] = (uint32_t)(millis() / 1000);
  Evento ev;
  size_t n = serializeJson(doc, ev.json, sizeof(ev.json));
  if (n == 0 || n >= sizeof(ev.json) - 1) return;
  if (xQueueSend(colaEventos, &ev, 0) != pdTRUE) {
    Evento basura;
    xQueueReceive(colaEventos, &basura, 0);
    eventosPerdidos = eventosPerdidos + 1;
    xQueueSend(colaEventos, &ev, 0);
  }
}

void responder(const char* id, bool ok, const char* motivo) {
  if (!id || !id[0]) return;
  Respuesta r;
  strlcpy(r.id, id, sizeof(r.id));
  r.ok = ok;
  strlcpy(r.motivo, motivo ? motivo : "", sizeof(r.motivo));
  xQueueSend(colaRespuestas, &r, 0);
}

// =====================================================================
//  SERVO DE ROTACIÓN CONTINUA — posición estimada por tiempo (sin topes)
//  Se detiene con el pulso NEUTRO (PULSO_PARADO_US), nunca quitando la señal:
//  muchos MG996R de 360° siguen girando o reaccionan a ruido sin pulsos.
// =====================================================================
static const uint32_t SERVO_HZ = 50;
static const uint8_t SERVO_BITS = 14;
#ifndef PULSO_PARADO_US
#define PULSO_PARADO_US 1500   // config.h antiguo sin este valor
#endif
static uint32_t posMs = 0;     // estimación: ms de "abrir" desde la marca de APAGADO

void servoPulso(uint16_t us) {
  if (us == 0) us = PULSO_PARADO_US;            // 0 = detener
  us = constrain(us, 1000, 2000);
  ledcWrite(PIN_SERVO, ((uint32_t)us * ((1UL << SERVO_BITS) - 1)) / (1000000UL / SERVO_HZ));
}

void girar(uint16_t pulso, uint32_t ms) {
  if (ms == 0) return;
  if (ms < 40) ms = 40;                        // mínimo 2 periodos del PWM
  servoPulso(pulso);
  vTaskDelay(pdMS_TO_TICKS(ms));
  // Detener: el LEDC aplica el cambio al final del periodo de 20 ms y un segundo
  // cambio dentro del mismo periodo puede perderse; se reescribe el neutro.
  servoPulso(0);
  vTaskDelay(pdMS_TO_TICKS(25));
  servoPulso(0);
  vTaskDelay(pdMS_TO_TICKS(150));
}

void moverA(Estado destino) {
  // Movimiento relativo puro: de la posición estimada a la del destino.
  uint32_t meta = TIEMPO_ESTADO[destino];
  if (meta > posMs) girar(PULSO_ABRIR_US, meta - posMs);
  else if (meta < posMs) girar(PULSO_CERRAR_US, (uint32_t)((posMs - meta) * FACTOR_CIERRE));
  posMs = meta;
}

// =====================================================================
//  MÁQUINA DE ESTADOS — solo se llama desde tareaSeguridad
// =====================================================================
void guardarEstado(Estado e, bool moviendo) {
  nvsEstado.putUChar("estado", (uint8_t)e);
  nvsEstado.putBool("moviendo", moviendo);
}

// Aplica una transición. Devuelve true si se aceptó. 'motivo' explica el rechazo.
bool transicionar(Estado destino, Origen origen, const char* idCmd, const char*& motivo) {
  motivo = "ok";
  Estado actual = g.estado;

  if (destino != APAGADO) {
    if (!g.confirmado)        { motivo = "estado_sin_confirmar";        return false; }
    if (g.alerta)             { motivo = "alerta_de_gas_activa";        return false; }
    if (actual == APAGADO)    { motivo = "apagado_requiere_presencia";  return false; }
    if (g.fase == SENSOR_FALLA){ motivo = "sensor_en_falla";            return false; }
  }

  if (destino == actual && g.confirmado) return true;   // nada que mover

  // Registrar intención antes de mover: si se va la luz a medio camino,
  // al reiniciar se sabrá que la posición es incierta.
  guardarEstado(destino, true);
  moverA(destino);
  guardarEstado(destino, false);

  bloquear();
  g.estado = destino;
  g.confirmado = true;
  g.version++;
  desbloquear();

  JsonDocument ev;
  ev["tipo"] = "estado_cambiado";
  ev["anterior"] = NOMBRE_ESTADO[actual];
  ev["nuevo"] = NOMBRE_ESTADO[destino];
  ev["origen"] = NOMBRE_ORIGEN[origen];
  if (idCmd && idCmd[0]) ev["comando_id"] = idCmd;
  encolarEvento(ev);
  Serial.printf("[estado] %s -> %s (%s)\n", NOMBRE_ESTADO[actual], NOMBRE_ESTADO[destino], NOMBRE_ORIGEN[origen]);
  return true;
}

void eventoRechazo(const char* tipo, const char* destino, Origen origen, const char* motivo) {
  JsonDocument ev;
  ev["tipo"] = tipo;
  if (destino) ev["solicitado"] = destino;
  ev["origen"] = NOMBRE_ORIGEN[origen];
  ev["motivo"] = motivo;
  encolarEvento(ev);
  Serial.printf("[rechazo] %s %s: %s\n", tipo, destino ? destino : "", motivo);
}

// =====================================================================
//  ALERTA DE GAS
// =====================================================================
void dispararAlerta(bool simulada, float ratio, uint32_t mv) {
  if (g.alerta) return;
  bloquear();
  g.alerta = true;
  g.alertaSimulada = simulada;
  g.version++;
  desbloquear();

  JsonDocument ev;
  ev["tipo"] = "alerta_gas";
  ev["simulada"] = simulada;
  ev["ratio"] = serialized(String(ratio, 2));
  ev["mv"] = mv;
  ev["estado_previo"] = NOMBRE_ESTADO[g.estado];
  encolarEvento(ev);
  Serial.printf("[ALERTA] gas ratio=%.2f -> APAGADO\n", ratio);

  const char* motivo;
  transicionar(APAGADO, ORIGEN_AUTOMATICO, nullptr, motivo);   // siempre permitido
}

// =====================================================================
//  SENSOR DE GAS (MQ) — variación relativa respecto a una línea base
// =====================================================================
static uint32_t inicioFase = 0;
static uint64_t sumaCalibracion = 0;
static uint32_t muestrasCalibracion = 0;
static uint8_t consecutivasAltas = 0;
static uint8_t consecutivasBajas = 0;

uint32_t leerPinMv() {
  uint32_t s = 0;
  for (int i = 0; i < 16; i++) s += analogReadMilliVolts(PIN_SENSOR_GAS);
  return s / 16;
}

void reiniciarSensor(bool saltarPrecalentamiento) {
  bloquear();
  g.fase = saltarPrecalentamiento ? SENSOR_CALIBRANDO : SENSOR_CALENTANDO;
  g.ratio = 0;
  g.lineaBase = 0;
  g.version++;
  desbloquear();
  inicioFase = millis();
  sumaCalibracion = 0;
  muestrasCalibracion = 0;
  consecutivasAltas = consecutivasBajas = 0;
}

void leerSensor() {
  uint32_t pinMv = leerPinMv();
  uint32_t mv = (uint32_t)(pinMv * FACTOR_DIVISOR);   // voltaje real en AO
  uint32_t transcurrido = millis() - inicioFase;

  bloquear();
  g.mvSensor = mv;
  desbloquear();

  switch (g.fase) {
    case SENSOR_CALENTANDO:
      if (transcurrido >= PRECALENTAMIENTO_S * 1000UL) {
        bloquear(); g.fase = SENSOR_CALIBRANDO; g.version++; desbloquear();
        inicioFase = millis();
        Serial.println("[sensor] precalentamiento terminado, calibrando línea base");
      }
      break;

    case SENSOR_CALIBRANDO:
      sumaCalibracion += mv;
      muestrasCalibracion++;
      if (transcurrido >= CALIBRACION_S * 1000UL && muestrasCalibracion > 0) {
        uint32_t base = sumaCalibracion / muestrasCalibracion;
        bool valida = base >= MV_MINIMO_VALIDO;
        bloquear();
        g.lineaBase = base;
        g.fase = valida ? SENSOR_LISTO : SENSOR_FALLA;
        g.version++;
        desbloquear();
        JsonDocument ev;
        ev["tipo"] = valida ? "sensor_listo" : "falla_sensor";
        ev["linea_base_mv"] = base;
        encolarEvento(ev);
        Serial.printf("[sensor] línea base = %u mV (%s)\n", base, valida ? "ok" : "FALLA");
        if (!valida) {
          const char* m;
          transicionar(APAGADO, ORIGEN_AUTOMATICO, nullptr, m);
        }
      }
      break;

    case SENSOR_LISTO: {
      float ratio = (float)mv / (float)g.lineaBase;
      bloquear(); g.ratio = ratio; desbloquear();

      // Sensor desconectado o dañado: a prueba de fallos -> APAGADO
      if (mv < MV_MINIMO_VALIDO) {
        if (++consecutivasBajas >= 10) {
          bloquear(); g.fase = SENSOR_FALLA; g.version++; desbloquear();
          JsonDocument ev;
          ev["tipo"] = "falla_sensor";
          ev["mv"] = mv;
          encolarEvento(ev);
          Serial.println("[sensor] FALLA: lectura casi cero, se apaga por seguridad");
          const char* m;
          transicionar(APAGADO, ORIGEN_AUTOMATICO, nullptr, m);
        }
        break;
      }
      consecutivasBajas = 0;

      bool alto = (ratio >= UMBRAL_ALERTA) || (pinMv >= MV_PIN_SATURADO);
      consecutivasAltas = alto ? consecutivasAltas + 1 : 0;
      if (consecutivasAltas >= LECTURAS_PARA_ALERTA) dispararAlerta(false, ratio, mv);
      // Una línea por lectura (1/s): evidencia de la adquisición en el monitor serial.
      Serial.printf("[sensor] mv=%u ratio=%.2f%s\n", mv, ratio, alto ? "  << ALTO" : "");
      break;
    }

    case SENSOR_FALLA:
      break;   // se sale con "recalibrar"
  }
}

// =====================================================================
//  BOTÓN LOCAL = botón BOOT de la placa ESP32 (GPIO 0, ya trae pull-up)
//    Pulsación corta (< 1 s): APAGADO de emergencia.
//    Mantener 3 s estando en APAGADO: registra que el piloto se encendió a mano.
//  (No mantenerlo presionado al conectar la corriente: entraría en modo de carga.)
// =====================================================================
static uint32_t botonDesde = 0;
static bool botonPresionado = false;
static bool botonLargoHecho = false;

void procesarComando(const Comando& c);   // adelanto

void revisarBoton() {
  bool presionado = digitalRead(PIN_BOTON) == LOW;
  uint32_t ahora = millis();
  if (presionado && !botonPresionado) {
    botonPresionado = true; botonDesde = ahora; botonLargoHecho = false;
  } else if (presionado && botonPresionado) {
    if (!botonLargoHecho && ahora - botonDesde >= 3000) {
      botonLargoHecho = true;
      Comando c{CMD_PILOTO_MANUAL, PILOTO, ORIGEN_LOCAL, ""};
      procesarComando(c);
    }
  } else if (!presionado && botonPresionado) {
    botonPresionado = false;
    uint32_t dur = ahora - botonDesde;
    if (!botonLargoHecho && dur >= 40 && dur < 1000) {
      Comando c{CMD_CAMBIAR, APAGADO, ORIGEN_LOCAL, ""};
      procesarComando(c);
    }
  }
}

// =====================================================================
//  COMANDOS (todos pasan por aquí, vengan de MQTT, serial, botón o rutina)
// =====================================================================
void procesarComando(const Comando& c) {
  const char* motivo = "ok";
  bool ok = false;

  switch (c.tipo) {
    case CMD_CAMBIAR:
      if (c.estado < 0 || c.estado >= NUM_ESTADOS) { motivo = "estado_invalido"; break; }
      ok = transicionar((Estado)c.estado, c.origen, c.id, motivo);
      if (!ok) eventoRechazo("comando_rechazado", NOMBRE_ESTADO[c.estado], c.origen, motivo);
      break;

    case CMD_CONFIRMAR:
      if (g.confirmado) { motivo = "ya_confirmado"; ok = true; break; }
      if (c.estado != (int8_t)g.estado) { motivo = "no_coincide_con_estado_guardado"; break; }
      if (g.alerta && g.estado != APAGADO) { motivo = "alerta_de_gas_activa"; break; }
      posMs = TIEMPO_ESTADO[g.estado];               // la perilla no se mueve
      bloquear(); g.confirmado = true; g.version++; desbloquear();
      { JsonDocument ev; ev["tipo"] = "estado_confirmado"; ev["estado"] = NOMBRE_ESTADO[g.estado];
        ev["origen"] = NOMBRE_ORIGEN[c.origen]; encolarEvento(ev); }
      ok = true;
      break;

    case CMD_RECONOCER:
      if (!g.alerta) { motivo = "sin_alerta"; ok = true; break; }
      if (!g.alertaSimulada && g.fase == SENSOR_LISTO && g.ratio >= UMBRAL_REARME) {
        motivo = "gas_aun_elevado"; break;
      }
      bloquear(); g.alerta = false; g.alertaSimulada = false; g.version++; desbloquear();
      consecutivasAltas = 0;
      { JsonDocument ev; ev["tipo"] = "alerta_reconocida"; ev["origen"] = NOMBRE_ORIGEN[c.origen];
        encolarEvento(ev); }
      ok = true;
      break;

    case CMD_SIMULAR_FUGA:
      dispararAlerta(true, g.ratio, g.mvSensor);
      ok = true;
      break;

    case CMD_RECALIBRAR:
      if (g.alerta && !g.alertaSimulada) { motivo = "alerta_de_gas_activa"; break; }
      reiniciarSensor(true);
      { JsonDocument ev; ev["tipo"] = "recalibracion_sensor"; ev["origen"] = NOMBRE_ORIGEN[c.origen];
        encolarEvento(ev); }
      ok = true;
      break;

    case CMD_PILOTO_MANUAL:
      // Única salida de APAGADO. Solo se acepta con origen LOCAL.
      if (c.origen != ORIGEN_LOCAL) { motivo = "requiere_presencia_fisica"; break; }
      if (g.estado != APAGADO)      { motivo = "no_esta_apagado"; break; }
      if (g.alerta)                 { motivo = "alerta_de_gas_activa"; break; }
      if (g.fase == SENSOR_FALLA)   { motivo = "sensor_en_falla"; break; }
      // La persona encendió el piloto a mano y dejó la perilla en PILOTO
      // con el acoplador puesto. El servo NO se mueve: solo se registra.
      guardarEstado(PILOTO, false);
      posMs = T_PILOTO_MS;
      bloquear(); g.estado = PILOTO; g.confirmado = true; g.version++; desbloquear();
      { JsonDocument ev; ev["tipo"] = "piloto_registrado_localmente"; ev["anterior"] = "APAGADO";
        ev["nuevo"] = "PILOTO"; ev["origen"] = "local"; encolarEvento(ev); }
      Serial.println("[estado] piloto registrado localmente -> PILOTO");
      ok = true;
      break;
  }

  if (!ok) Serial.printf("[comando] rechazado: %s\n", motivo);
  responder(c.id, ok, motivo);
}

// =====================================================================
//  RUTINAS — se ejecutan aquí, con la hora local (NTP). Si se cae
//  internet, siguen funcionando con el reloj interno.
// =====================================================================
static int ultimoMinutoRevisado = -1;

void revisarRutinas() {
  if (!relojSincronizado()) return;
  struct tm t;
  if (!getLocalTime(&t, 0)) return;
  int clave = t.tm_yday * 1440 + t.tm_hour * 60 + t.tm_min;
  if (clave == ultimoMinutoRevisado) return;
  ultimoMinutoRevisado = clave;

  Rutina copia[MAX_RUTINAS];
  uint8_t n;
  bloquear();
  n = numRutinas;
  memcpy(copia, rutinas, sizeof(Rutina) * n);
  desbloquear();

  for (uint8_t i = 0; i < n; i++) {
    const Rutina& r = copia[i];
    if (r.hora != t.tm_hour || r.minuto != t.tm_min) continue;
    if (!(r.dias & (1 << t.tm_wday))) continue;
    const char* motivo;
    bool ok = transicionar((Estado)r.estado, ORIGEN_RUTINA, nullptr, motivo);
    JsonDocument ev;
    ev["tipo"] = ok ? "rutina_ejecutada" : "rutina_omitida";
    ev["solicitado"] = NOMBRE_ESTADO[r.estado];
    ev["hora"] = String(r.hora) + ":" + (r.minuto < 10 ? "0" : "") + String(r.minuto);
    if (!ok) ev["motivo"] = motivo;
    encolarEvento(ev);
    Serial.printf("[rutina] %02u:%02u -> %s : %s\n", r.hora, r.minuto, NOMBRE_ESTADO[r.estado], motivo);
  }
}

// =====================================================================
//  TAREA DE SEGURIDAD
// =====================================================================
void tareaSeguridad(void*) {
  uint32_t ultLectura = 0, ultRutina = 0;
  TickType_t marca = xTaskGetTickCount();
  for (;;) {
    revisarBoton();

    Comando c;
    while (xQueueReceive(colaComandos, &c, 0) == pdTRUE) procesarComando(c);

    uint32_t ahora = millis();
    if (ahora - ultLectura >= 1000) { ultLectura = ahora; leerSensor(); }
    if (ahora - ultRutina >= 1000)  { ultRutina = ahora;  revisarRutinas(); }

    // Regla complementaria: con alerta activa, el estado debe ser APAGADO.
    if (g.alerta && g.estado != APAGADO) {
      const char* m; transicionar(APAGADO, ORIGEN_AUTOMATICO, nullptr, m);
    }

    vTaskDelayUntil(&marca, pdMS_TO_TICKS(50));
  }
}

// =====================================================================
//  RED: MQTT
// =====================================================================
static char idsRecientes[8][40];
static uint8_t idxIds = 0;

bool idRepetido(const char* id) {
  for (auto& r : idsRecientes) if (strcmp(r, id) == 0) return true;
  strlcpy(idsRecientes[idxIds], id, 40);
  idxIds = (idxIds + 1) % 8;
  return false;
}

void publicarRespuestaDirecta(const char* id, bool ok, const char* motivo) {
  JsonDocument d;
  d["id"] = id; d["ok"] = ok; d["motivo"] = motivo;
  char buf[160]; serializeJson(d, buf);
  mqtt.publish(tRespuesta.c_str(), buf, false);
}

void aplicarRutinasJson(const char* json, bool guardar) {
  JsonDocument d;
  if (deserializeJson(d, json)) { Serial.println("[rutinas] JSON inválido"); return; }
  Rutina nuevas[MAX_RUTINAS];
  uint8_t n = 0;
  for (JsonObject r : d["rutinas"].as<JsonArray>()) {
    if (n >= MAX_RUTINAS) break;
    int h = r["h"] | -1, m = r["m"] | -1, dias = r["dias"] | 0;
    int e = estadoDesdeTexto(r["estado"] | "");
    if (h < 0 || h > 23 || m < 0 || m > 59 || dias <= 0 || dias > 127 || e < 0) continue;
    nuevas[n++] = Rutina{(uint8_t)h, (uint8_t)m, (uint8_t)dias, (int8_t)e};
  }
  uint32_t ver = d["version"] | 0;
  bloquear();
  memcpy(rutinas, nuevas, sizeof(Rutina) * n);
  numRutinas = n;
  versionRutinas = ver;
  g.version++;
  desbloquear();
  if (guardar) {
    nvsRutinas.putString("json", json);
    JsonDocument ev;
    ev["tipo"] = "rutinas_actualizadas";
    ev["cantidad"] = n;
    ev["version"] = ver;
    encolarEvento(ev);
  }
  Serial.printf("[rutinas] %u rutinas cargadas (versión %u)\n", n, ver);
}

void alRecibirMqtt(char* topico, byte* payload, unsigned int largo) {
  String t(topico);

  if (t == tRutinas) {
    String json; json.reserve(largo + 1);
    for (unsigned i = 0; i < largo; i++) json += (char)payload[i];
    aplicarRutinasJson(json.c_str(), true);
    return;
  }
  if (t != tComando) return;

  JsonDocument d;
  if (deserializeJson(d, payload, largo)) return;
  const char* id = d["id"] | "";
  const char* accion = d["accion"] | "";
  if (!id[0]) return;
  if (idRepetido(id)) return;                      // duplicado de QoS 1

  // Antirrepetición: un comando viejo capturado no debe poder reenviarse.
  uint32_t ts = d["ts"].as<uint32_t>();
  if (relojSincronizado()) {
    long dif = (long)time(nullptr) - (long)ts;
    if (ts == 0 || labs(dif) > VENTANA_COMANDO_S) {
      publicarRespuestaDirecta(id, false, "comando_expirado");
      return;
    }
  }

  Comando c{};
  c.origen = ORIGEN_WEB;
  c.estado = -1;
  strlcpy(c.id, id, sizeof(c.id));

  if (!strcmp(accion, "ping"))                { publicarRespuestaDirecta(id, true, "pong"); return; }
  else if (!strcmp(accion, "cambiar_estado"))  { c.tipo = CMD_CAMBIAR;  c.estado = estadoDesdeTexto(d["estado"] | ""); }
  else if (!strcmp(accion, "confirmar_estado")){ c.tipo = CMD_CONFIRMAR; c.estado = estadoDesdeTexto(d["estado"] | ""); }
  else if (!strcmp(accion, "reconocer_alerta")){ c.tipo = CMD_RECONOCER; }
  else if (!strcmp(accion, "simular_fuga"))    { c.tipo = CMD_SIMULAR_FUGA; }
  else if (!strcmp(accion, "recalibrar_sensor")){ c.tipo = CMD_RECALIBRAR; }
  else { publicarRespuestaDirecta(id, false, "accion_desconocida"); return; }
  // Nota: CMD_PILOTO_MANUAL NO existe por MQTT. Es imposible pedirlo a distancia.

  if (xQueueSend(colaComandos, &c, 0) != pdTRUE) publicarRespuestaDirecta(id, false, "ocupado");
}

void publicarEstado() {
  Instantanea s;
  bloquear(); s = g; uint32_t vr = versionRutinas; uint8_t nr = numRutinas; desbloquear();
  JsonDocument d;
  d["estado"] = NOMBRE_ESTADO[s.estado];
  d["confirmado"] = s.confirmado;
  d["alerta"] = s.alerta;
  d["alerta_simulada"] = s.alertaSimulada;
  d["sensor"] = NOMBRE_FASE[s.fase];
  d["ratio"] = serialized(String(s.ratio, 2));
  d["mv"] = s.mvSensor;
  d["linea_base_mv"] = s.lineaBase;
  d["rssi"] = WiFi.RSSI();
  d["rutinas"] = nr;
  d["rutinas_version"] = vr;
  d["hora_sincronizada"] = relojSincronizado();
  d["ts"] = relojSincronizado() ? (uint32_t)time(nullptr) : 0;
  d["uptime_s"] = (uint32_t)(millis() / 1000);
  d["eventos_pendientes"] = (uint32_t)uxQueueMessagesWaiting(colaEventos);
  d["eventos_perdidos"] = (uint32_t)eventosPerdidos;
  char buf[512];
  serializeJson(d, buf);
  mqtt.publish(tEstado.c_str(), buf, true);        // retenido
}

bool conectarMqtt() {
  Serial.printf("[mqtt] conectando a %s:%d ...\n", MQTT_HOST, MQTT_PORT);
  bool ok = mqtt.connect(DEVICE_ID, MQTT_USUARIO, MQTT_CONTRASENA,
                         tConexion.c_str(), 1, true, "offline");   // última voluntad
  if (!ok) { Serial.printf("[mqtt] error %d\n", mqtt.state()); return false; }
  mqtt.subscribe(tComando.c_str(), 1);
  mqtt.subscribe(tRutinas.c_str(), 1);
  mqtt.publish(tConexion.c_str(), "online", true);
  publicarEstado();
  Serial.println("[mqtt] conectado");
  return true;
}

// =====================================================================
//  RED: HTTPS de eventos (historial)
// =====================================================================
// 1 = enviado, 0 = reintentar después, -1 = descartar (rechazo permanente)
int enviarEvento(const char* json) {
  HTTPClient http;
  http.setTimeout(8000);
  if (!http.begin(tlsHttps, URL_EVENTOS)) return 0;
  http.addHeader("Content-Type", "application/json");
  http.addHeader("Authorization", String("Bearer ") + TOKEN_DISPOSITIVO);
  int codigo = http.POST((uint8_t*)json, strlen(json));
  http.end();
  if (codigo >= 200 && codigo < 300) return 1;
  Serial.printf("[https] código %d\n", codigo);
  if (codigo == 400 || codigo == 422) return -1;   // evento mal formado: no bloquear la cola
  return 0;                                        // 401, 5xx, sin red: reintentar
}

// =====================================================================
//  CONSOLA SERIAL (cuenta como presencia física)
// =====================================================================
void ayuda() {
  Serial.println(F(
    "\nComandos (115200 baudios, fin de línea \\n):\n"
    "  estado              muestra el estado actual\n"
    "  set <ESTADO>        PILOTO|BAJO|MEDIO|ALTO|APAGADO (mismas reglas que la app)\n"
    "  apagar              APAGADO inmediato\n"
    "  piloto              registra que encendiste el piloto A MANO y dejaste la perilla en PILOTO\n"
    "  confirmar <ESTADO>  tras reinicio, confirma el estado guardado\n"
    "  fuga                dispara la alerta de gas\n"
    "  reconocer           reconoce la alerta de gas\n"
    "  recalibrar          nueva línea base del sensor\n"
    "  rutinas             lista las rutinas guardadas\n"));
}

void consolaSerial() {
  static String linea;
  while (Serial.available()) {
    char ch = Serial.read();
    if (ch == '\r') continue;
    if (ch != '\n') { if (linea.length() < 60) linea += ch; continue; }
    linea.trim();
    String cmd = linea, arg;
    int sp = linea.indexOf(' ');
    if (sp > 0) { cmd = linea.substring(0, sp); arg = linea.substring(sp + 1); arg.trim(); }
    linea = "";
    cmd.toLowerCase();

    Comando c{};
    c.origen = ORIGEN_LOCAL;
    c.estado = -1;
    bool enviar = true;
    if (cmd == "set")             { c.tipo = CMD_CAMBIAR;  c.estado = estadoDesdeTexto(arg.c_str()); }
    else if (cmd == "apagar")     { c.tipo = CMD_CAMBIAR;  c.estado = APAGADO; }
    else if (cmd == "piloto")     { c.tipo = CMD_PILOTO_MANUAL; c.estado = PILOTO; }
    else if (cmd == "confirmar")  { c.tipo = CMD_CONFIRMAR; c.estado = estadoDesdeTexto(arg.c_str()); }
    else if (cmd == "fuga")       { c.tipo = CMD_SIMULAR_FUGA; }
    else if (cmd == "reconocer")  { c.tipo = CMD_RECONOCER; }
    else if (cmd == "recalibrar") { c.tipo = CMD_RECALIBRAR; }
    else {
      enviar = false;
      if (cmd == "estado") {
        Instantanea s; bloquear(); s = g; desbloquear();
        Serial.printf("Estado=%s confirmado=%d alerta=%d%s sensor=%s mv=%u base=%u ratio=%.2f\n",
          NOMBRE_ESTADO[s.estado], s.confirmado, s.alerta, "",
          NOMBRE_FASE[s.fase], s.mvSensor, s.lineaBase, s.ratio);
        Serial.printf("WiFi=%d MQTT=%d hora=%d eventos_pendientes=%u\n", WiFi.isConnected(),
          mqtt.connected(), relojSincronizado(), (unsigned)uxQueueMessagesWaiting(colaEventos));
      } else if (cmd == "rutinas") {
        bloquear();
        for (uint8_t i = 0; i < numRutinas; i++)
          Serial.printf("  %02u:%02u dias=0x%02X -> %s\n", rutinas[i].hora, rutinas[i].minuto,
                        rutinas[i].dias, NOMBRE_ESTADO[rutinas[i].estado]);
        desbloquear();
      } else if (cmd.length()) ayuda();
    }
    if (enviar) xQueueSend(colaComandos, &c, 0);
  }
}

// =====================================================================
//  SETUP
// =====================================================================
void setup() {
  Serial.begin(115200);
  delay(300);
  Serial.println("\n=== Boiler IoT — prototipo académico ===");

  pinMode(PIN_LED_RED, OUTPUT);
  pinMode(PIN_BOTON, INPUT_PULLUP);
  analogSetPinAttenuation(PIN_SENSOR_GAS, ADC_11db);

  // Servo: PWM con pulso neutro desde el arranque (detenido).
  ledcAttach(PIN_SERVO, SERVO_HZ, SERVO_BITS);
  servoPulso(0);

  mtx = xSemaphoreCreateMutex();
  colaComandos = xQueueCreate(8, sizeof(Comando));
  colaRespuestas = xQueueCreate(8, sizeof(Respuesta));
  colaEventos = xQueueCreate(30, sizeof(Evento));

  // ---- Estado guardado ----
  nvsEstado.begin("boiler", false);
  nvsRutinas.begin("rutinas", false);
  bool primeraVez = !nvsEstado.isKey("estado");
  uint8_t guardado = nvsEstado.getUChar("estado", APAGADO);
  bool moviendo = nvsEstado.getBool("moviendo", false);
  if (guardado >= NUM_ESTADOS) guardado = APAGADO;

  g = Instantanea{};
  g.estado = (Estado)guardado;
  // APAGADO se confirma solo: es el estado seguro y para salir de él
  // hace falta presencia física. Cualquier otro requiere confirmación.
  g.confirmado = (g.estado == APAGADO) && !moviendo;
  g.version = 1;
  posMs = TIEMPO_ESTADO[g.estado];   // se asume que la perilla quedó donde se guardó
  Serial.printf("[arranque] estado guardado=%s%s -> %s\n", NOMBRE_ESTADO[g.estado],
                moviendo ? " (movimiento interrumpido)" : "",
                g.confirmado ? "confirmado" : "ESPERA CONFIRMACIÓN (no se moverá el servo)");

  String rut = nvsRutinas.getString("json", "");
  if (rut.length()) aplicarRutinasJson(rut.c_str(), false);

  reiniciarSensor(false);

  {
    JsonDocument ev;
    ev["tipo"] = "arranque";
    ev["estado_guardado"] = NOMBRE_ESTADO[g.estado];
    ev["confirmado"] = g.confirmado;
    ev["movimiento_interrumpido"] = moviendo;
    ev["primera_vez"] = primeraVez;
    ev["motivo_reinicio"] = (int)esp_reset_reason();
    encolarEvento(ev);
  }

  // ---- Tarea de seguridad: prioridad mayor que loop() ----
  xTaskCreatePinnedToCore(tareaSeguridad, "seguridad", 8192, nullptr, 3, nullptr, 1);

  // ---- Red ----
  String base = String("boiler/") + DEVICE_ID + "/";
  tEstado = base + "estado";
  tConexion = base + "conexion";
  tComando = base + "comando";
  tRutinas = base + "rutinas";
  tRespuesta = base + "respuesta";

#ifdef TLS_INSEGURO_SOLO_PRUEBAS
  Serial.println("!!! TLS SIN VERIFICAR — solo para depurar !!!");
  tlsMqtt.setInsecure();
  tlsHttps.setInsecure();
#else
  tlsMqtt.setCACert(CERTIFICADOS_RAIZ);
  tlsHttps.setCACert(CERTIFICADOS_RAIZ);
#endif
  mqtt.setServer(MQTT_HOST, MQTT_PORT);
  mqtt.setCallback(alRecibirMqtt);
  mqtt.setBufferSize(2048);
  mqtt.setKeepAlive(30);
  mqtt.setSocketTimeout(10);

  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  ayuda();
}

// =====================================================================
//  LOOP (red y consola). Nada de seguridad depende de esto.
// =====================================================================
void loop() {
  static bool ntpIniciado = false;
  static uint32_t ultIntentoMqtt = 0, ultEstado = 0, ultLectura = 0, proximoHttp = 0;
  static uint32_t ultVersion = 0, ultWifiOk = 0;
  uint32_t ahora = millis();

  consolaSerial();

  // ---- WiFi ----
  bool wifi = WiFi.isConnected();
  if (wifi) ultWifiOk = ahora;
  else if (ahora - ultWifiOk > 30000) { WiFi.reconnect(); ultWifiOk = ahora; }

  if (wifi && !ntpIniciado) {
    configTzTime(ZONA_HORARIA, "pool.ntp.org", "time.google.com", "time.cloudflare.com");
    ntpIniciado = true;
    Serial.printf("[wifi] conectado, IP %s\n", WiFi.localIP().toString().c_str());
  }

  // TLS necesita la hora para validar certificados.
  bool redLista = wifi && relojSincronizado();

  // ---- MQTT ----
  if (redLista && !mqtt.connected() && ahora - ultIntentoMqtt > 5000) {
    ultIntentoMqtt = ahora;
    conectarMqtt();
  }
  if (mqtt.connected()) {
    mqtt.loop();

    Respuesta r;
    while (xQueueReceive(colaRespuestas, &r, 0) == pdTRUE) publicarRespuestaDirecta(r.id, r.ok, r.motivo);

    uint32_t v; bloquear(); v = g.version; desbloquear();
    if (v != ultVersion || ahora - ultEstado > INTERVALO_ESTADO_S * 1000UL) {
      ultVersion = v; ultEstado = ahora;
      publicarEstado();
    }
  } else {
    Respuesta r;   // sin conexión no hay a quién responder
    while (xQueueReceive(colaRespuestas, &r, 0) == pdTRUE) {}
  }

  // ---- Lectura periódica para el historial ----
  if (ahora - ultLectura > INTERVALO_LECTURA_S * 1000UL) {
    ultLectura = ahora;
    Instantanea s; bloquear(); s = g; desbloquear();
    if (s.fase == SENSOR_LISTO) {
      JsonDocument ev;
      ev["tipo"] = "lectura";
      ev["ratio"] = serialized(String(s.ratio, 2));
      ev["mv"] = s.mvSensor;
      ev["estado"] = NOMBRE_ESTADO[s.estado];
      encolarEvento(ev);
    }
  }

  // ---- Envío de eventos por HTTPS (uno por vuelta) ----
  if (redLista && (int32_t)(ahora - proximoHttp) >= 0) {
    Evento ev;
    if (xQueuePeek(colaEventos, &ev, 0) == pdTRUE) {
      int res = enviarEvento(ev.json);
      if (res != 0) { xQueueReceive(colaEventos, &ev, 0); proximoHttp = ahora + 200; }
      else proximoHttp = ahora + 30000;          // reintento en 30 s
    }
  }

  // ---- LED azul: fijo = MQTT ok, lento = solo WiFi, rápido = sin WiFi,
  //      doble destello = ALERTA DE GAS (tiene prioridad) ----
  bool alerta; bloquear(); alerta = g.alerta; desbloquear();
  bool led = alerta ? ((ahora % 1000) < 100 || ((ahora % 1000) > 200 && (ahora % 1000) < 300))
           : mqtt.connected() ? true : (wifi ? (ahora / 800) % 2 : (ahora / 150) % 2);
  digitalWrite(PIN_LED_RED, led);

  delay(10);
}
