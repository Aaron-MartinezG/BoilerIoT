// =====================================================================
//  include/config.example.h  ->  cópialo como  include/config.h  y llena tus datos.
//  config.h contiene secretos: NO lo subas a Git (ya está en .gitignore).
// =====================================================================
#pragma once

// ---------------- Identidad del dispositivo ----------------
#define DEVICE_ID            "boiler-01"          // igual que DEVICE_ID en la app web

// ---------------- WiFi ----------------
#define WIFI_SSID            "TuRed"
#define WIFI_PASSWORD        "TuContrasena"

// ---------------- MQTT sobre TLS ----------------
#define MQTT_HOST            "xxxxxxxx.s1.eu.hivemq.cloud"   // o tu host de EMQX Cloud
#define MQTT_PORT            8883
#define MQTT_USUARIO         "dispositivo-boiler-01"
#define MQTT_CONTRASENA      "cambia-esto"

// ---------------- API de eventos (HTTPS) ----------------
#define URL_EVENTOS          "https://tu-proyecto.vercel.app/api/dispositivo/eventos"
#define TOKEN_DISPOSITIVO    "pega-aqui-el-DEVICE_TOKEN-de-vercel"

// Solo para depurar si el TLS falla. NUNCA en la demostración final.
// #define TLS_INSEGURO_SOLO_PRUEBAS

// ---------------- Pines (ESP32 DevKit V1, 30 pines) ----------------
#define PIN_SERVO            13   // señal del servo (cable naranja)
#define PIN_SENSOR_GAS       34   // AO del MQ-6 (sensor alimentado a 3.3 V)
#define PIN_LED_RED          2    // LED azul integrado de la placa
#define PIN_BOTON            0    // botón BOOT integrado de la placa

// ---------------- Servo de rotación continua (360°) ----------------
// Obtén TODOS estos valores con el entorno  calibracion  (pio run -e calibracion).
#define PULSO_ABRIR_US       1420   // gira hacia MAX
#define PULSO_CERRAR_US      1580   // gira hacia APAGADO
#define PULSO_PARADO_US      1500   // pulso neutro: el servo queda quieto (ajustar con  ps )
#define T_PILOTO_MS          300    // ms girando "abrir" desde la marca de APAGADO
#define T_BAJO_MS            600
#define T_MEDIO_MS           1000
#define T_ALTO_MS            1500   // ms hasta la marca de MAX
#define FACTOR_CIERRE        1.00f  // (tiempo para cerrar) / (tiempo para abrir)

// ---------------- Sensor de gas (MQ-6 alimentado a 3.3 V, sin divisor) ----------------
#define FACTOR_DIVISOR       1.0f   // sin divisor: la lectura es directa
#define PRECALENTAMIENTO_S   120    // la hoja de datos pide más; ver guía
#define CALIBRACION_S        30     // promedio para la línea base
#define UMBRAL_ALERTA        1.5f   // alerta si lectura >= 1.5 x línea base
#define UMBRAL_REARME        1.2f   // se puede reconocer la alerta bajo 1.2 x
#define LECTURAS_PARA_ALERTA 3      // lecturas seguidas (1 por segundo)
#define MV_MINIMO_VALIDO     400     // por debajo: sensor desconectado (pin suelto lee ~140 mV; aire limpio ~2000)
#define MV_PIN_SATURADO      3100   // ADC al tope: se trata como gas alto

// ---------------- Red ----------------
#define ZONA_HORARIA         "CST6"         // Ciudad de México (sin horario de verano)
#define INTERVALO_ESTADO_S   30             // latido MQTT
#define INTERVALO_LECTURA_S  600            // lectura de gas al historial (10 min)
#define VENTANA_COMANDO_S    120            // antirrepetición: comandos más viejos se rechazan
