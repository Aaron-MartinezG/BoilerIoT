#include <Arduino.h>
/*
 * prueba_sensor_gas — lee el MQ-6 (alimentado a 3.3 V) y muestra la variación
 * respecto a una línea base. Abre el Graficador Serie (115200) para verlo.
 *
 * El sensor necesita precalentarse: los primeros minutos la lectura baja
 * poco a poco. La línea base se toma a los 2 minutos. Para probar, acerca
 * (SIN encender) un encendedor de gas y presiona el botón para soltar un
 * poco de gas cerca del sensor: el valor "ratio" debe subir.
 */
const int PIN_SENSOR = 34;
const float FACTOR_DIVISOR = 1.0f;   // sensor a 3.3 V, sin divisor
uint32_t base = 0;

uint32_t leer() {
  uint32_t s = 0;
  for (int i = 0; i < 16; i++) s += analogReadMilliVolts(PIN_SENSOR);
  return (uint32_t)((s / 16) * FACTOR_DIVISOR);
}

void setup() {
  Serial.begin(115200);
  analogSetPinAttenuation(PIN_SENSOR, ADC_11db);
}

void loop() {
  uint32_t mv = leer();
  if (!base && millis() > 120000) {
    uint64_t s = 0;
    for (int i = 0; i < 30; i++) { s += leer(); delay(100); }
    base = s / 30;
  }
  float ratio = base ? (float)mv / base : 0;
  Serial.printf("mv:%u base:%u ratio_x1000:%u\n", mv, base, (unsigned)(ratio * 1000));
  delay(1000);
}
