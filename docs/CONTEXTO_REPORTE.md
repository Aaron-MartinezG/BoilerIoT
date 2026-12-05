# Boiler IoT: contexto completo para el reporte final (LIS537)

Este documento reúne **todo** lo necesario para redactar el reporte final con la plantilla
`LIS537_Plantilla_Reporte_ProyectoFinal`: qué es el sistema, cómo está construido, qué se probó,
qué cifras se midieron, qué problemas aparecieron y cómo se resolvieron. Sigue el mismo orden de
secciones que la plantilla.

**Cómo usarlo**

- Lo marcado como **[COMPLETAR]** depende del equipo (nombres, matrículas, costos, fotos,
  capturas, diagramas, decisiones). No lo inventen.
- Las cifras marcadas como **medidas** salen de los registros reales del monitor serial y de
  pruebas hechas entre el 3 y el 5 de diciembre de 2026. Las marcadas **[MEDIR]** faltan por
  medir con cronómetro o captura.
- La plantilla **no acepta diagramas en texto (ASCII)**. Al final de cada sección de diagramas
  va el código **Mermaid** para importarlo en draw.io (*Organizar → Insertar → Avanzado →
  Mermaid*) y ahí darle formato; o dibújenlos directamente en draw.io siguiendo la descripción.
- Redacción: primera persona del plural («logramos») o impersonal («se logró»). Usar
  «requisito», no «requerimiento». Toda figura y tabla se cita en el texto antes de aparecer y se
  interpreta.
- **Ninguna clave ni contraseña** va en el reporte ni en el repositorio. Este documento no
  contiene ninguna.

---

## 0. Resumen en un párrafo

Boiler IoT es un dispositivo de **adaptación (retrofit)** para un calentador de agua de gas LP
(boiler) ya instalado: un servomotor gira la perilla original del boiler entre sus posiciones
(APAGADO, PILOTO, MIN, ENCENDIDO, MAX), un sensor MQ-6 vigila la presencia de gas LP y una
aplicación web permite controlarlo y revisar su historial desde el teléfono. El nodo es una ESP32
que se comunica por **MQTT sobre TLS** con un broker en la nube (EMQX Cloud Serverless); la
aplicación web (Next.js en Vercel) publica comandos y recibe el estado en tiempo real, y los
eventos se guardan en una base de datos PostgreSQL (Supabase). La **seguridad vive en el
firmware**: ante una alerta de gas o una falla del sensor el nodo cierra el gas (APAGADO) sin
esperar a nadie, y nunca se puede salir de APAGADO a distancia, solo con presencia física. Se
probó sobre una perilla de demostración **sin gas conectado**.

---

## Portada y datos del equipo

| Campo | Valor sugerido |
| --- | --- |
| Nombre del proyecto | **Boiler IoT**: control remoto y monitoreo de fugas para calentadores de gas LP **[COMPLETAR si el equipo prefiere otro nombre comercial]** |
| Descripción breve | ESP32 DevKit V1, sensor de gas MQ-6 y servomotor MG996R de 360°; MQTT sobre TLS (EMQX Cloud); aplicación web Next.js en Vercel con base de datos Supabase. |
| Línea de investigación | Sugerencia: **2.6 Territorios Inteligentes** (hogar conectado y seguro), alternativa **1.5 Salud Integral** (prevención de intoxicaciones e incendios por gas). **[COMPLETAR: la que eligió el equipo]** |
| Tipo de proyecto | **[COMPLETAR]** (p. ej. prototipo de adaptación / sistema de monitoreo y telecontrol) |
| Salón y grupo, equipo, fecha | **[COMPLETAR]** |
| Ciclo | Agosto–diciembre 2026 |
| Integrantes y matrículas | **[COMPLETAR]** |

Recordatorio de la plantilla: el reporte lleva **impresa** la hoja de descripción del proyecto final.

---

## 1. Introducción

### 1.1 Objetivo (redacción sugerida)

> Diseñar, implementar y validar un sistema IoT de adaptación para calentadores de gas LP
> existentes que, con una ESP32, un sensor de gas MQ-6 y un servomotor acoplado a la perilla
> original, permita cambiar remotamente la intensidad del calentador entre cinco estados desde
> una aplicación web, publique su estado por MQTT sobre TLS, registre los eventos en una base de
> datos y lleve el calentador a APAGADO de forma automática, sin depender de la red, ante una
> alerta de gas o una falla del sensor.

### 1.2 Función del sistema

**Descripción general.** El usuario es una persona que tiene en casa un boiler de gas LP de
perilla manual. El sistema le permite subir, bajar o apagar el calentador desde el teléfono,
programar rutinas por horario y ver cuánto tiempo estuvo en cada intensidad. A la vez vigila la
presencia de gas: si detecta una posible fuga, o si el propio sensor falla, cierra el gas solo y
avisa en la aplicación.

**Funciones verificables** (cada una se rastrea a un requisito de la Tabla 3):

1. **Monitoreo**: lectura del sensor de gas cada **1 s** (promedio de 16 muestras del ADC), expresada
   como razón respecto a una línea base tomada en aire limpio; publicada a la app cada **2 s** y
   guardada en la base de datos cada **60 s**.
2. **Decisión / alarma**: alerta de gas si la lectura es ≥ **1.5 × línea base** (o el ADC se
   satura, ≥ 3100 mV) durante **3 lecturas seguidas** ⇒ APAGADO automático. Falla de sensor si la
   lectura es < **400 mV** durante **10 s** ⇒ APAGADO automático.
3. **Visualización y registro**: aplicación web con estado confirmado, lectura del sensor,
   conexión, alerta; historial con bitácora de eventos y tiempo en cada estado (Supabase).
4. **Telecontrol**: cambiar entre PILOTO, BAJO, MEDIO, ALTO; apagar; confirmar el estado tras un
   reinicio; reconocer la alerta; recalibrar el sensor; probar la alerta; crear rutinas
   horarias. **Salir de APAGADO a distancia es imposible por diseño.**

### 1.3 Línea de investigación y problema (Tabla 1)

| Línea y programa | Problema que atiende | Usuario o beneficiario | Cómo lo atiende la solución IoT |
| --- | --- | --- | --- |
| 2.6 Territorios Inteligentes **[o la elegida]** | Los boilers de gas LP de perilla manual se quedan encendidos en alto cuando no se necesita agua caliente (desperdicio de gas) y una fuga pasa desapercibida, con riesgo de intoxicación o explosión. Cambiar el boiler por uno «inteligente» es caro. | Hogares con boiler de gas LP de perilla manual (muy común en México). | Se adapta al boiler existente sin modificar su parte de gas: controla la perilla a distancia y por horario, registra el uso y cierra el gas solo ante una alerta o falla del sensor. |

Párrafo de apoyo: el problema pertenece a la línea porque convierte un aparato doméstico
existente en un dispositivo conectado y seguro sin reemplazarlo; para el usuario cambia que ya no
depende de ir físicamente al boiler para bajarlo o apagarlo, y que una posible fuga produce una
acción inmediata y un aviso. **[Ajustar a la línea elegida.]**

### 1.4 Alcance y requisitos

**Tabla 2: Alcance**

| Incluye | No incluye |
| --- | --- |
| Un nodo ESP32 con servo de 360° acoplado a la perilla, sensor MQ-6, botón local (BOOT), MQTT sobre TLS, aplicación web con inicio de sesión, rutinas horarias, historial en base de datos y apagado automático por alerta o falla. Pruebas sobre una perilla de demostración sin gas. | Conexión a gas real; certificación de seguridad; detector de gas certificado; encendido remoto desde APAGADO; aplicación móvil nativa; varios dispositivos o usuarios; posición absoluta del servo (no hay sensor de posición). |

**Tabla 3: Requisitos (propuesta, con lo que se midió en la Sección 6)**

| ID | Requisito | Criterio de aceptación (medible) | Cómo se verificó | Justificación |
| --- | --- | --- | --- | --- |
| R1 | Cerrar el gas ante una alerta de gas. | La orden de APAGADO se ejecuta en ≤ 1 s después de declarar la alerta, y la app muestra la alerta en ≤ 5 s. | Botón «Probar alerta de gas» con el boiler en PILOTO/MEDIO; tiempos del monitor serial; app observada. | Una fuga con el gas abierto es el riesgo principal. |
| R2 | Ir a estado seguro ante falla del sensor. | APAGADO automático en ≤ 15 s después de desconectar la señal del sensor. | Desconectar el cable AO (GPIO 34) con el boiler en MEDIO; marcas de tiempo del serial. | Sin sensor, el sistema no puede vigilar fugas: no debe seguir encendido. |
| R3 | Cambiar la intensidad a distancia. | El estado pedido en la app queda confirmado por el nodo en ≤ 5 s; tiempo de ida y vuelta de un comando < 1 s (mediana). | Cambios PILOTO→BAJO→MEDIO→ALTO→… desde la app; 20 comandos `ping` cronometrados. | Es la función principal del producto. |
| R4 | Salir de APAGADO solo con presencia física. | 0 caminos remotos para salir de APAGADO; con el botón BOOT mantenido 3 s se registra PILOTO. | Revisión del firmware y de la app; prueba con BOOT. | Encender gas a distancia sin nadie presente es peligroso. |
| R5 | Detectar pérdida de conexión y recuperarse sin mover el actuador. | La app muestra «desconectado» en ≤ 60 s; al volver la energía, el nodo reconecta en ≤ 15 s y no mueve el servo hasta que el usuario confirma el estado. | Corte de energía con el boiler en MEDIO; app observada; serial al reconectar. | Tras un reinicio la posición de la perilla es incierta. |

---

## 2. Material

### 2.1 Hardware (Tabla 4)

| Componente | Descripción y especificación | Cant. | Costo aprox. |
| --- | --- | --- | --- |
| ESP32 DevKit V1 (30 pines) | ESP32-WROOM-32, doble núcleo 240 MHz, Wi-Fi 2.4 GHz, 4 MB flash, convertidor USB-serie CH340 (aparece como puerto COM). | 1 | **[COMPLETAR] MXN** |
| Placa expansora para ESP32 | Entrada USB-C «USB5V» (5 V), jack DC 6.5–16 V (no usado), puente **JUMP** que fija el voltaje de los pines V (5V · V · 3V3), bloque GND/5V/3.3V y filas S-V-G por GPIO. | 1 | **[COMPLETAR]** |
| Servomotor MG996R 360° | Rotación continua (no tiene posición: se controla por tiempo de giro). Señal PWM 50 Hz; 1500 µs = detenido. | 1 | **[COMPLETAR]** |
| Módulo sensor de gas MQ-6 | Sensor de GLP/butano/propano con salida analógica AO y digital DO (DO sin usar). Alimentado a 3.3 V (ver limitaciones). | 1 | **[COMPLETAR]** |
| Fuente 5 V 3 A | Eliminador CGW-0530, entrada 100–240 V CA, salida 5 V ⎓ 3 A con conector USB-C, a la entrada «USB5V» de la expansora. | 1 | **[COMPLETAR]** |
| Acoplador / soporte del servo | Soporte que une el eje del servo con el centro de la perilla (sobre el tornillo). | 1 | **[COMPLETAR]** |
| Caja y perilla de demostración | Caja que simula el boiler con la perilla de control original (marcas APAGADO, PILOTO, MIN, ENCENDIDO, MAX), **sin gas**. | 1 | **[COMPLETAR]** |
| Cables Dupont y cable USB | Conexiones y programación. | — | **[COMPLETAR]** |

No se usan resistencias, capacitores, botón externo, LED externo ni zumbador: el botón local es
el **BOOT** de la placa y el indicador es el **LED azul integrado (GPIO 2)**.

### 2.2 Software, servicios e infraestructura (Tabla 5)

| Herramienta o servicio | Uso en el proyecto | Versión |
| --- | --- | --- |
| PlatformIO Core | Compilar y cargar el firmware. | 6.2.0 |
| Plataforma pioarduino | Soporte ESP32 para PlatformIO. | 54.03.21 (= Arduino-ESP32 3.2.1, ESP-IDF 5.4) |
| PubSubClient | Cliente MQTT del firmware. | 2.8 |
| ArduinoJson | Mensajes JSON en el firmware. | 7.4.3 |
| EMQX Cloud Serverless | Broker MQTT en la nube (plan gratuito), MQTT/TLS 8883 y WebSocket/TLS 8084. | Servicio administrado (dic 2026) |
| Next.js | Aplicación web y API del backend. | 15.5.29 |
| React | Interfaz de usuario. | 19.3.1 |
| MQTT.js | Cliente MQTT del backend y del navegador. | 5.17.0 |
| Supabase (PostgreSQL) | Base de datos de eventos, lecturas y rutinas. | supabase-js 2.120.0 |
| Vercel | Hospedaje de la aplicación web (plan Hobby). | Vercel CLI 68.6.0 |
| Node.js | Compilación y pruebas de la web. | 24.8.0 |
| Visual Studio Code | Editor. | **[COMPLETAR]** |
| Claude Code (Claude Opus 5.5) | Asistencia de programación y depuración (ver 10.2). | dic 2026 |

---

## 3. Procedimiento

### 3.1 Arquitectura del sistema (Figura 1)

Componentes y quién hace qué:

- **Nodo ESP32** (modo **estación** Wi-Fi, sin punto de acceso): lee el sensor, mueve el servo,
  atiende el botón BOOT, ejecuta las rutinas con su reloj (NTP) y aplica **todas** las reglas de
  seguridad. Publica su estado por MQTT/TLS y envía eventos a la API por HTTPS.
- **Red**: Wi-Fi doméstico 2.4 GHz → internet.
- **Broker EMQX Cloud** (us-east-1): reparte el estado del nodo, los comandos y las rutinas.
- **Backend (API de Next.js en Vercel)**: inicia sesión del usuario, valida y publica los
  comandos y las rutinas con su credencial MQTT de backend, recibe los eventos del nodo por HTTPS
  y los guarda en la base de datos, y entrega el historial.
- **Base de datos Supabase (PostgreSQL)**: tablas `dispositivos`, `eventos`, `lecturas_gas`, `rutinas`.
- **Cliente (navegador o teléfono)**: la app web; recibe el estado **directo del broker** por
  WebSocket seguro con una credencial de solo lectura.

Flujo de **telemetría** (nodo → usuario): ESP32 → MQTT/TLS → EMQX → WSS → navegador; y
ESP32 → HTTPS → API → Supabase → historial.
Flujo de **comandos** (usuario → nodo): navegador → HTTPS → API (valida sesión y acción) →
MQTT/TLS → EMQX → ESP32 → respuesta por MQTT.

```mermaid
flowchart LR
  subgraph Casa["Casa (Wi-Fi 2.4 GHz)"]
    S[Sensor MQ-6] --> N[ESP32 DevKit V1]
    B[Botón BOOT] --> N
    N --> SV[Servo MG996R 360° → perilla]
  end
  N -- "MQTT/TLS 8883: estado, conexión, respuesta" --> E[(EMQX Cloud)]
  E -- "comando, rutinas" --> N
  N -- "HTTPS + token: eventos" --> API[API Next.js en Vercel]
  API -- "MQTT/TLS: comando, rutinas" --> E
  API <--> DB[(Supabase PostgreSQL)]
  E -- "WSS 8084: estado (solo lectura)" --> W[Navegador / teléfono]
  W -- "HTTPS: login, comandos, rutinas, historial" --> API
```

### 3.2 Justificación de la arquitectura y del protocolo

- **MQTT** por el modelo de publicación/suscripción: el navegador recibe el estado sin conocer al
  nodo, el nodo recibe comandos sin abrir puertos en la casa (conexión saliente), los mensajes
  **retenidos** dan el último estado al abrir la app, y la **última voluntad** avisa cuando el nodo
  se cae (R5).
- **Broker administrado (EMQX Cloud)** en lugar de uno propio: TLS con certificado válido y sin
  servidor que mantener. Se planeó HiveMQ Cloud, pero en diciembre de 2026 su plan gratuito ya no
  estaba disponible y se cambió a EMQX sin modificar código (solo configuración).
- **La seguridad en el nodo** (R1, R2, R4): las decisiones críticas no dependen de la red ni de la
  nube. **Limitación aceptada**: el telecontrol y las alertas en la app dependen de Wi-Fi, del
  broker y de servicios gratuitos de terceros.
- **HTTPS para eventos** (en vez de que el backend escuche MQTT siempre): Vercel no mantiene
  procesos permanentes, así que el nodo envía los eventos a la API y los encola si no hay red.

### 3.3 Conexiones físicas (Figura 2)

**[COMPLETAR: fotografía anotada del montaje o esquemático propio en draw.io/Fritzing.]**

| Conexión | Dónde |
| --- | --- |
| Puente JUMP | entre **5V** y **V** (todos los pines V de la expansora a 5 V) |
| Servo | fila **D13**: naranja → S (señal), rojo → V (5 V), café → G |
| MQ-6 VCC | pin **3.3V** del bloque de alimentación (nunca a un pin V) |
| MQ-6 GND | GND del bloque |
| MQ-6 AO | pin **S** de la fila **D34** (GPIO 34) |
| MQ-6 DO | sin conectar |
| Fuente 5 V | USB-C «USB5V» de la expansora |
| Laptop | USB del ESP32 (programación y monitor serial) |

Restricciones de pin consideradas:

- **GPIO 34** es solo entrada y pertenece al **ADC1**: el ADC2 no se puede usar con Wi-Fi activo.
- **Niveles de 3.3 V**: el MQ-6 se alimenta a 3.3 V para que AO nunca supere 3.3 V, porque no se
  contaba con resistencias para un divisor de voltaje (ver limitación en 7.1).
- **GPIO 0 (BOOT)** es pin de arranque: se usa como botón local con su pull-up; no debe
  mantenerse presionado al encender (entraría en modo de carga).
- **GPIO 13** (señal del servo) queda flotando en modo de carga: el servo puede moverse un poco al
  programar, por eso se desacopla antes de cargar firmware.
- **GPIO 2**: LED azul integrado como indicador.
- **Tierra común**: el servo y la ESP32 comparten GND y la fuente de 5 V de la expansora.
- **Alimentación**: con la laptop conectada, el ESP32 también alimenta el riel de 5 V por VIN;
  por eso la laptop sola puede mover el servo.

### 3.4 Firmware del nodo (resumen en prosa, sin tablas, sin copiar código)

#### 3.4.1 Inicialización

Orden en `setup()`: (1) puerto serie a 115200 baudios y mensaje de arranque; (2) pines: LED,
botón BOOT con pull-up, atenuación del ADC del sensor; (3) PWM del servo (LEDC, 50 Hz, 14 bits)
**con el pulso neutro desde el primer instante**, para que el servo quede quieto; (4) objetos de
FreeRTOS: mutex y colas de comandos, respuestas y eventos (30 eventos); (5) lectura del estado
guardado en memoria no volátil (NVS): si era APAGADO se confirma solo; si era otro, el servo **no se
mueve** hasta que el usuario confirme el estado o pida APAGADO; (6) carga de las rutinas guardadas;
(7) creación de la tarea de seguridad (prioridad 3, núcleo 1); (8) certificados raíz para TLS,
cliente MQTT (buffer 2048 B, keepalive 30 s) y Wi-Fi en modo estación.

Así, la parte de seguridad (servo, sensor, botón) queda operando antes de depender de la red.
**Si la red o el broker no están al arrancar**, el nodo sigue funcionando en local (sensor,
alertas, botón, rutinas con el reloj si ya se sincronizó) y reintenta: Wi-Fi en segundo plano y
MQTT cada 5 s, solo cuando ya hay hora NTP (TLS necesita la hora para validar certificados).
Se verificó en el monitor serial: `[arranque] estado guardado=…`, `[wifi] conectado, IP …` a los
~4 s y `[mqtt] conectado` a los **7.4–9.1 s** del arranque (medido en 5 arranques).

#### 3.4.2 Organización del programa

Dos actividades en paralelo con FreeRTOS:

- **`tareaSeguridad`** (núcleo 1, prioridad 3, ciclo fijo de 50 ms con `vTaskDelayUntil`): atiende
  el botón BOOT y los comandos en cola en cada ciclo, lee el sensor cada 1 s (promedio de 16
  lecturas), gestiona sus fases (precalentamiento 120 s → línea base 30 s → listo / falla), evalúa
  la alerta, revisa cada segundo si toca ejecutar una rutina (una vez por minuto programado) y es **la única que mueve el servo y cambia el estado** (máquina de estados).
- **`loop()`**: Wi-Fi, NTP, MQTT/TLS (reconexión, publicación del estado cada 2 s o al cambiar),
  envío de eventos por HTTPS (uno a la vez, con reintento), lectura de lecturas para el historial
  cada 60 s, LED de estado y consola serial.

Se comunican por **colas** (comandos hacia la tarea; respuestas y eventos hacia el loop) y un
**mutex** protege la estructura de estado compartida. El tiempo se mide con `millis()`; los únicos
retardos bloqueantes son los del movimiento del servo dentro de la tarea de seguridad (como máximo
2.4 s de giro), que no bloquean la red. Si la cola de eventos se llena (sin internet), se descarta
el más viejo y se cuenta como perdido.

Memoria (compilación final): **RAM 47 948 B de 327 680 B (14.6 %)**; **flash 1 125 666 B de
1 310 720 B (85.9 %)**.

Control del servo de rotación continua: no tiene posición, así que se mueve **por tiempo**. Cada
estado tiene un tiempo de giro medido desde APAGADO (PILOTO 350 ms, BAJO 850 ms, MEDIO 1350 ms,
ALTO 2400 ms), con pulsos de 1000 µs (abrir) y 2000 µs (cerrar). El movimiento es **relativo**
(destino − posición estimada) y al cerrar se multiplica por `FACTOR_CIERRE` (1.00). Para
detenerlo se envía el **pulso neutro de 1500 µs** (no se quita la señal) y cada giro dura al menos
40 ms (ver problemas en 6.2).

#### 3.4.3 Estado seguro y recuperación del enlace

- **Estado seguro = APAGADO** (perilla cerrada). Se llega automáticamente ante: alerta de gas
  (3 lecturas seguidas ≥ 1.5 × línea base), falla del sensor (lectura < 400 mV durante 10 s) o
  pulsación corta del botón BOOT.
- **Pérdida de red o broker**: el nodo **no cambia de estado** (no apaga ni enciende por perder
  red); sigue midiendo, alertando y ejecutando rutinas con su reloj. Reintenta MQTT cada 5 s. Los
  eventos se encolan (hasta 30) y se envían al volver. El broker publica la última voluntad
  `offline` y la app muestra «Dispositivo desconectado».
- **Reinicio o corte de energía**: el estado se guarda en NVS. Al volver, si no era APAGADO, el
  nodo **no mueve el servo** hasta que el usuario confirma en la app el estado en que quedó (o pide
  APAGADO), porque la perilla pudo moverse.
- **Comandos inválidos**: se rechazan y se responden con el motivo (acción desconocida, estado
  inválido, transición prohibida, alerta activa, sin confirmar). **Antirrepetición**: se descartan
  comandos con marca de tiempo a más de 120 s o con `id` repetido.
- **Comprobación**: R1 con «Probar alerta de gas», R2 desconectando AO, R5 con corte de energía
  (resultados en la Sección 6).

### 3.5 Comunicación (Tablas 6 y 7, Figura 3)

**Tabla 6: Parámetros de la sesión**

| Parámetro | Valor y justificación |
| --- | --- |
| Broker y puerto | EMQX Cloud Serverless (región us-east-1); **8883 MQTT/TLS** para el nodo y el backend; **8084 WebSocket/TLS** (ruta `/mqtt`) para el navegador. |
| Identificador y prefijo | Client ID del nodo = `boiler-01` (DEVICE_ID); tópicos `boiler/boiler-01/…`. El navegador usa un ID aleatorio `web-xxxxxxxx`. **[COMPLETAR si el curso exige prefijo por salón/equipo]** |
| Keep alive | **30 s** en el nodo: equilibrio entre detectar una caída en ≈ 45 s (1.5 × keepalive) y no gastar tráfico. |
| Última voluntad | Tópico `boiler/boiler-01/conexion`, mensaje `offline`, **retenido**, QoS 1. Al conectar, el nodo publica `online` retenido. |
| Reconexión | Wi-Fi automática; MQTT cada **5 s** sin límite de reintentos (solo con hora NTP válida). |
| Seguridad | TLS con verificación de certificado; ver Sección 4. |

**Tabla 7: Tópicos** (prefijo `boiler/boiler-01/`)

| Tópico | Publica → recibe | Contenido | QoS y retenido | Frecuencia |
| --- | --- | --- | --- | --- |
| `estado` | Nodo → app | estado, confirmado, alerta, fase del sensor, mv, ratio, línea base, RSSI, rutinas, hora sincronizada, ts, eventos pendientes | QoS 0, **retenido** | Cada 2 s y en cada cambio |
| `conexion` | Nodo / broker → app | `online` / `offline` (última voluntad) | QoS 1, retenido | Al conectar / al caerse |
| `comando` | Backend → nodo | `{id, accion, estado?, ts}` | QoS 1, no retenido | Por acción del usuario |
| `respuesta` | Nodo → app | `{id, ok, motivo}` | QoS 0, no retenido | Una por comando |
| `rutinas` | Backend → nodo | lista de rutinas `{hora, minuto, dias, estado}` y versión | QoS 1, **retenido** | Al crear/editar/borrar una rutina |

Acciones válidas en `comando`: `cambiar_estado`, `confirmar_estado`, `reconocer_alerta`,
`simular_fuga` (botón «Probar alerta de gas»), `recalibrar_sensor`, `ping`. **No existe ninguna
acción para salir de APAGADO.**

Ejemplos de mensajes (para el «Código 1» de la plantilla):

```json
{"estado":"MEDIO","confirmado":true,"alerta":false,"sensor":"listo","mv":2042,"ratio":1.00,"rssi":-58,"ts":1796496600}
```

```json
{"id":"4f6c…","accion":"cambiar_estado","estado":"ALTO","ts":1796496682}
{"id":"4f6c…","ok":true,"motivo":"ok"}
```

Además, por HTTPS: `POST /api/dispositivo/eventos` con `Authorization: Bearer <token del
dispositivo>` y un evento JSON (cambio de estado, alerta, falla de sensor, rutina, reinicio,
lectura periódica).

Figura 3, diagrama de secuencia (telemetría y comando con confirmación):

```mermaid
sequenceDiagram
  participant N as ESP32
  participant B as EMQX
  participant A as API (Vercel)
  participant W as App web
  N->>B: PUBLISH estado (retenido, cada 2 s)
  B->>W: estado (WSS)
  W->>A: POST /api/comando {cambiar_estado, ALTO}
  A->>B: PUBLISH comando {id, accion, estado, ts} QoS 1
  B->>N: comando
  N->>N: valida (reglas, ts, id) y mueve el servo
  N->>B: PUBLISH respuesta {id, ok}
  N->>B: PUBLISH estado {ALTO, confirmado}
  B->>W: respuesta y estado → «confirmado»
  N->>A: POST /api/dispositivo/eventos (HTTPS + token)
  A->>A: guarda en Supabase
```

### 3.6 Plataforma web

#### 3.6.1 Backend y almacenamiento

- **API de Next.js 15.5 (rutas de servidor en Vercel)**: `/api/login` y `/api/logout` (sesión con
  cookie firmada HMAC); `/api/comando` (valida sesión y acción, publica en MQTT con la credencial de
  backend, devuelve el `id`); `/api/rutinas` y `/api/rutinas/[id]` (CRUD en Supabase y publica la
  lista retenida); `/api/historial` (eventos, lecturas y tiempo por estado);
  `/api/mqtt-credenciales` (entrega la credencial **de solo lectura** del broker solo tras iniciar
  sesión); `/api/dispositivo/eventos` (recibe eventos del ESP32 con token Bearer y los guarda).
  `middleware.ts` protege todo excepto el login y la API del dispositivo.
- **Supabase (PostgreSQL)**: tablas `dispositivos`, `eventos` (bitácora), `lecturas_gas` (una por
  minuto en la versión de demostración) y `rutinas`. RLS activado **sin políticas** (la clave pública
  no accede a nada); solo el backend usa la clave secreta. Retención sugerida: lecturas 90 días,
  eventos 1 año (función `limpiar_datos_viejos`).
- **EMQX Cloud**: tres usuarios: `dispositivo-boiler-01` (nodo), `backend-boiler` (API) y
  `web-lectura` (navegador).

#### 3.6.2 Interfaz (Figuras 4…, Tabla 8)

**[COMPLETAR: capturas reales de cada pantalla, legibles.]** Pantallas: inicio de sesión, control
(principal), rutinas, historial. Diseño de una columna pensado primero para teléfono, con
navegación inferior y botones de al menos 56 px de alto.

**Tabla 8: Elementos de la interfaz**

| Elemento | Variable o comando | Origen | Actualización |
| --- | --- | --- | --- |
| Indicador de conexión («Dispositivo en línea / desconectado», «último dato hace…») | Conexión del nodo y antigüedad del dato | Tópicos `conexion` y `estado` (WSS) | Inmediata / cada 2 s |
| Estado confirmado (texto grande) | Estado actual de la perilla | `estado` | Cada 2 s y al cambiar |
| Aviso «Solicitado: X, esperando confirmación» | Comando pendiente | `respuesta` y `estado` | Hasta confirmar o 20 s |
| Botones de intensidad (PILOTO, BAJO, MEDIO, ALTO) y APAGAR (con confirmación) | `cambiar_estado` | `POST /api/comando` → `comando` | Por acción |
| Tarjeta «⚠ POSIBLE FUGA DE GAS» con instrucciones de seguridad y «Reconocer alerta» | Alerta y `reconocer_alerta` | `estado.alerta`; `POST /api/comando` | Inmediata |
| Tarjeta «El dispositivo se reinició» (Confirmar / Apagar) | `confirmar_estado` | `estado.confirmado = false` | Tras un reinicio |
| Sensor de gas: estado (calentando/listo/falla) y lectura relativa «× línea base»; rutinas; señal Wi-Fi | Fase, ratio, RSSI | `estado` | Cada 2 s |
| «Pruebas del sistema»: Probar alerta de gas, Recalibrar sensor | `simular_fuga`, `recalibrar_sensor` | `POST /api/comando` | Por acción |
| Rutinas: lista, activar/desactivar, borrar, nueva (hora, días, estado) | Rutinas | `/api/rutinas` → tópico `rutinas` | Por acción |
| Historial: tiempo en cada estado, resumen, bitácora | Eventos y lecturas | `/api/historial` (Supabase) | Al abrir |

#### 3.6.3 Telecontrol

- **Cambiar intensidad**: PILOTO, BAJO, MEDIO o ALTO (solo si el nodo está en línea, confirmado,
  sin alerta, con sensor sano y **fuera de APAGADO**).
- **Apagar**: siempre permitido (con diálogo de confirmación).
- **Confirmar estado** tras un reinicio: debe coincidir con el estado guardado.
- **Reconocer alerta**: solo cuando el sensor vuelve bajo 1.2 × línea base (o si la alerta fue de prueba).
- **Recalibrar sensor**: nueva línea base de 30 s (también para salir de la falla de sensor).
- **Probar alerta de gas**: dispara la cadena completa de alerta.
- **Rutinas**: a una hora y días de la semana, pasar a un estado (no APAGADO→encendido: las
  rutinas tampoco pueden salir de APAGADO).

### 3.7 Diagrama de flujo del sistema completo (Figura 5)

```mermaid
flowchart TD
  A[Lectura del sensor cada 1 s] --> B{¿Fase del sensor?}
  B -- calentando / línea base --> A
  B -- listo --> C{¿mv menor a 400 mV por 10 s?}
  C -- sí --> F[Falla de sensor → APAGADO automático]
  C -- no --> D{¿ratio ≥ 1.5 por 3 lecturas?}
  D -- sí --> G[Alerta → APAGADO automático → evento]
  D -- no --> A
  F --> P[Publicar estado / encolar evento]
  G --> P
  U[Usuario en la app] --> Q[POST /api/comando] --> R[MQTT comando] --> S{¿Permitido por la máquina de estados?}
  S -- no --> T[Respuesta con motivo]
  S -- sí --> V[Mover servo por tiempo] --> P
  P --> W[MQTT estado → app] 
  P --> X[HTTPS evento → Supabase → historial]
```

---

## 4. Ciberseguridad

Resumen de mitigaciones aplicadas (qué dato viaja, cómo se vulneraría, qué daño causaría,
configuración). **Sin claves.** Referenciar el Hito 6 para las pruebas de seguridad hechas antes.
**[COMPLETAR: resultados del Hito 6 si aplica.]**

1. **TLS en todos los canales.** Nodo↔broker MQTT/TLS 8883 con verificación del certificado
   del broker contra certificados raíz incluidos en el firmware (`certificados.h`: Let's Encrypt,
   Google Trust Services, DigiCert, Amazon, USERTrust); navegador↔broker WSS 8084; nodo→API y
   navegador→API por HTTPS. *Dato*: estado del boiler y comandos. *Sin mitigación*: alguien en la
   misma Wi-Fi leería o alteraría comandos. *Daño*: encender o subir el gas sin autorización, o
   saber cuándo la casa está vacía.
2. **Credenciales separadas en el broker**: `dispositivo-boiler-01`, `backend-boiler` y
   `web-lectura`. El navegador nunca recibe la credencial que publica comandos; recibe la de solo
   lectura **después** de iniciar sesión. Los comandos solo salen del backend tras validar sesión y
   acción. *Limitación*: en el plan gratuito no se configuraron reglas por tópico (ACL); EMQX sí las
   permite y quedan como trabajo futuro (ver 7.1).
3. **Autenticación de la app**: contraseña de acceso, cookie de sesión firmada con HMAC
   (`SESSION_SECRET`), `middleware.ts` protege todas las rutas salvo login y la API del nodo;
   retardo de 800 ms en login fallido contra fuerza bruta.
4. **Autenticación del nodo hacia la API**: `Authorization: Bearer` con un token aleatorio de 256 bits.
5. **Base de datos**: RLS activado sin políticas; la clave pública no puede leer ni escribir; la
   clave secreta solo vive en el servidor (Vercel) y tiene permisos únicamente sobre las 4 tablas.
6. **Antirrepetición**: comandos con `ts` fuera de ±120 s o `id` repetido se descartan. *Dato*: un
   comando capturado. *Daño evitado*: reenviarlo más tarde.
7. **Reglas de seguridad en el firmware** (no en la nube): nadie puede salir de APAGADO a distancia,
   ni siquiera con las credenciales del backend; alerta y falla de sensor apagan sin red.
8. **Secretos fuera del código**: `config.h` (firmware) y `.env.local` (web) están en `.gitignore`;
   en Vercel se guardan como variables de entorno cifradas. Se verificó que ningún secreto aparece
   en los archivos del repositorio.

### 4.1 Aclaración (texto obligatorio)

> Las pruebas de seguridad de este proyecto se realizaron en un entorno seguro y controlado
> (**[red doméstica del equipo / red del laboratorio]**, equipo propio y dispositivos del equipo,
> con cuentas propias de EMQX Cloud, Supabase y Vercel) y no en sistemas de terceros.

Recuadro: «Ninguna clave, contraseña ni certificado privado aparece en el reporte ni en el código anexo.»

---

## 5. Inteligencia artificial

### 5.1 Dictamen (sugerido)

> El sistema no incorpora inteligencia artificial. Las dos decisiones que toma (alerta de gas y
> falla del sensor) dependen de un solo valor frente a umbrales fijos (1.5 × línea base durante 3 s;
> menos de 400 mV durante 10 s), que son verificables y deterministas; no existen datos reales de
> fugas para entrenar ni evaluar un modelo (no hay gas conectado y la respuesta del sensor a 3.3 V es
> mínima), y una decisión de seguridad no debe depender de un clasificador ni de un servicio externo.
> Los umbrales se evalúan en el nodo, sin red. Se elimina la Sección 5.2.

(Las 5 preguntas guía de la plantilla se responden con esto pero **no** se incluyen en el reporte.)

---

## 6. Pruebas

### 6.1 Evidencia (Figura 6)

**[COMPLETAR: foto del montaje, captura de la app en cada estado, captura del monitor serial,
captura de la consola de EMQX con el cliente conectado, captura del historial en la app.]**

### 6.2 Resumen de pruebas (para redactar en prosa, sin tablas)

Condiciones generales: perilla de demostración sin gas, laptop + fuente de 5 V, Wi-Fi doméstico
2.4 GHz, broker EMQX en us-east-1, app en Vercel. Instrumentos: monitor serial con marcas de tiempo,
scripts de prueba con MQTT.js en la laptop, app en el navegador, cronómetro **[si se usó]**.

**Pruebas y resultados medidos**

1. **Inicialización (R5)**: en 5 arranques el nodo se conectó a Wi-Fi a los ~4 s y a MQTT/TLS a los
   **7.4–9.1 s**; la app pasó a «en línea».
2. **Sensor (función 1)**: precalentamiento de 120 s y línea base de 30 s; líneas base medidas
   entre **2002 y 2242 mV** en distintos arranques; en aire limpio la razón osciló entre **0.89 y
   1.04** (ruido ±5 %). Antes, con el entorno `sensor`, la lectura fue estable (~2416 mV, ratio 0.99).
3. **Telecontrol (R3)**: cambios PILOTO→BAJO→MEDIO→ALTO y de regreso, todos confirmados por el
   nodo; el giro más largo (APAGADO→ALTO) dura 2.4 s. **Latencia**: 20 comandos `ping` desde la
   laptop vía EMQX: **20/20 respuestas, RTT mínimo 139 ms, mediana 221 ms, promedio 256 ms, máximo
   1234 ms** ⇒ latencia de ida estimada ≈ **110 ms** (mediana/2). (Medido desde la laptop, que actúa
   como backend; no incluye el salto por la API de Vercel.)
4. **Alerta de gas (R1)**: con el boiler en PILOTO, «Probar alerta de gas» ⇒ en el mismo segundo el
   serial registró la alerta y `PILOTO -> APAGADO (automatico)` (11:46:28); la app mostró la tarjeta
   de alerta y el LED hizo doble destello. Tiempo hasta la tarjeta en la app: **[MEDIR, esperado
   ≤ 2 s]**.
5. **Gas real con encendedor**: gas butano de un encendedor (sin flama) a 2–3 cm: la lectura subió
   solo de ~2190 a **2318 mV (1.03×)**, dentro del ruido; **no alcanza el umbral**. Por eso la
   alerta se demuestra con la prueba del sistema (ver limitación del sensor a 3.3 V).
6. **Falla del sensor (R2)**: con el boiler en MEDIO se desconectó AO: última lectura válida 12:29:49,
   falla declarada 12:29:59 (**10 s**), APAGADO 12:30:01 (**12 s en total**). Recuperación: reconectar
   AO y «Recalibrar sensor».
7. **Salida de APAGADO (R4)**: la app no ofrece ningún botón para salir de APAGADO; BOOT 3 s registró
   `piloto registrado localmente -> PILOTO`.
8. **Corte de energía y reconexión (R5)**: en MEDIO se desconectó la alimentación; la app mostró
   «Dispositivo desconectado» (última voluntad; teórico ≈ 45 s, **[MEDIR con cronómetro]**). Al
   reconectar, el nodo volvió a MQTT en ~8 s, mostró `estado guardado=MEDIO -> ESPERA CONFIRMACIÓN`
   y no movió el servo hasta confirmar en la app.
9. **Calibración del servo**: tiempos medidos avanzando siempre en sentido «abrir»: PILOTO 350,
   BAJO 850, MEDIO 1350, ALTO 2400 ms. El recorrido completo de ida y vuelta (comando `r`) terminó
   exacto en APAGADO con `FACTOR_CIERRE = 1.00`.

**Problemas encontrados (síntoma → causa → solución → verificación)**

1. *No compilaba el firmware* → compilador del ESP32 a medio descargar, el instalador de Espressif no
   funciona desde Git Bash (MSys) y la descarga de 386 MB superaba el límite de 300 s → descarga
   manual con `curl` e instalación desde PowerShell; además `click` 8.5 rompía la herramienta de carga
   → se fijó `click` 8.1.8 → los tres entornos compilan.
2. *El servo se quedó girando sin parar* (dos veces) → (a) el firmware «detenía» el servo quitando la
   señal y muchos MG996R de 360° siguen girando sin pulsos; (b) en un giro de 20 ms (un solo periodo
   del PWM) el periférico LEDC perdía la orden de paro porque aplica el cambio al final del periodo →
   paro con **pulso neutro de 1500 µs**, giro mínimo de **40 ms** y el neutro se **reescribe** tras
   25 ms → se repitió 5 veces la secuencia que fallaba (`a 100`, `c 20`) y el servo se detuvo siempre.
3. *Poca fuerza y giro lento* → se descartó la fuente (funciona sola) y el puente JUMP (bien en 5 V);
   el servo es simétrico pero lento (~35° en 0.3 s a máxima velocidad) → se calibró con pulsos
   máximos 1000/2000 µs.
4. *Correcciones pequeñas hacia atrás no movían la perilla* → holgura de engranes y acople al invertir
   el giro → llegar a cada marca **siempre abriendo**; regresar a APAGADO y volver a avanzar.
5. *El regreso quedaba pasado de APAGADO* con `FACTOR_CIERRE` 1.06 → la medición manual dependía del
   tiempo de reacción al presionar Enter (0.94 y 1.06 en dos intentos) → se agregó el comando `f` para
   fijarlo y se validó **1.00** con el recorrido completo.
6. *El broker planeado (HiveMQ Cloud) ya no tenía plan gratuito* → se migró a **EMQX Cloud
   Serverless** sin cambiar código; se probaron las 3 credenciales.
7. *Supabase respondía «permission denied»* → los proyectos nuevos no dan permisos automáticos sobre
   tablas creadas por SQL → `grant` solo para `service_role` (agregado a `esquema.sql`).
8. *El sensor reaccionaba poco al gas* → el calefactor del MQ-6 está diseñado para 5 V y a 3.3 V queda
   frío → se documentó como limitación y la alerta se demuestra con la prueba del sistema.
9. *La lectura del sensor tardaba en verse en la app* → el estado se publicaba cada 30 s → se bajó a
   **2 s** y el serial imprime una lectura por segundo.
10. *Desconectar el sensor no se detectaba* → el pin suelto del ADC no lee 0 V sino ~142 mV y el umbral
    era 30 mV → umbral a **400 mV** → falla detectada en 10 s.
11. *La app decía «el dispositivo no confirmó» aunque sí confirmaba* → carrera de tiempos: la respuesta
    del nodo llegaba al navegador antes de que la app registrara la orden pendiente → se guardan las
    respuestas tempranas por `id` y la confirmación también se acepta con `confirmado:true` del estado →
    verificado con corte de energía y confirmación.
12. *La placa se reinicia al enchufar la fuente* → pico de corriente sin capacitor → limitación
    declarada; se conecta la fuente antes de operar.
13. *El servo se mueve un poco al cargar firmware* → en modo de carga GPIO 13 queda flotando → se
    desacopla el servo antes de programar.

### 6.3 Resultados

| Requisito | Medido | ¿Cumple? |
| --- | --- | --- |
| R1 alerta ⇒ APAGADO ≤ 1 s; app ≤ 5 s | APAGADO en el mismo segundo de la alerta; app **[MEDIR]** | Sí (nodo); app por medir |
| R2 falla de sensor ⇒ APAGADO ≤ 15 s | 12 s (10 s detección + 2 s) | Sí, margen 3 s |
| R3 confirmación ≤ 5 s; RTT mediana < 1 s | Giro máx. 2.4 s + publicación ≤ 2 s; RTT mediana 221 ms | Sí |
| R4 sin salida remota de APAGADO | 0 acciones remotas; BOOT 3 s → PILOTO | Sí |
| R5 «desconectado» ≤ 60 s; reconexión ≤ 15 s sin mover el servo | ≈ 45 s teórico **[MEDIR]**; MQTT 7.4–9.1 s; espera confirmación | Sí (reconexión); desconexión por medir |
| Detección real de gas con el MQ-6 a 3.3 V | +3 % con butano de encendedor | **No**: limitación de hardware |

Interpretación: los tiempos de respuesta son adecuados para un calentador doméstico (la perilla
tarda más en girar que la red en entregar el comando). La decisión de diseño derivada: si el
producto continuara, el sensor debe alimentarse a 5 V con un divisor en AO.

---

## 7. Discusión

### 7.1 Limitaciones y trabajo futuro

Limitaciones:

- **Prototipo académico sin certificación**, probado **sin gas conectado**.
- **Servo de 360° sin sensor de posición**: la posición se estima por tiempo y el error se acumula;
  holgura al invertir el giro; depende de que nadie mueva la perilla a mano con el sistema apagado.
- **MQ-6 a 3.3 V**: casi no detecta gas (calefactor frío); no sustituye a un detector certificado.
- **Una sola fuente sin capacitor**: reinicio al conectar la fuente; alimentación como punto único de falla.
- **Botón local improvisado** (BOOT de la placa).
- **Servicios gratuitos de terceros** (EMQX, Supabase, Vercel) y sin reglas ACL por tópico configuradas.
- La consola del servicio gratuito de HiveMQ dejó de ofrecerse durante el proyecto: dependencia de proveedores.

Trabajo futuro: alimentar el MQ-6 a 5 V con divisor de voltaje (2 resistencias) o usar un sensor
digital; sensor de posición (potenciómetro o servo de 180° con retroalimentación) o finales de
carrera; capacitor de 470–1000 µF en la entrada de 5 V; configurar ACL en EMQX (el navegador solo
suscribe, solo el backend publica `comando`); zumbador y botón físico propios; notificaciones push;
electroválvula de corte certificada en la línea de gas.

---

## 8. Conclusiones (puntos a cubrir)

1. Objetivo: se cumplió el control remoto de 5 estados, la publicación por MQTT/TLS, el registro en
   base de datos y el apagado automático en el nodo.
2. Cifras: conexión a MQTT en 7.4–9.1 s; RTT mediana 221 ms (20/20); falla de sensor ⇒ APAGADO en
   12 s; alerta ⇒ APAGADO en < 1 s; firmware 14.6 % RAM / 85.9 % flash.
3. Competencias: FreeRTOS y concurrencia, control de un servo de rotación continua por tiempo, MQTT
   con TLS y última voluntad, backend sin servidor, seguridad por capas, depuración con registros.
4. Limitación principal honesta: el sensor a 3.3 V no detecta el gas de forma útil.
5. Trabajo futuro: ver 7.1.

---

## 9. Anexos

- **Anexo A. Código fuente**: enlace al repositorio de GitHub **[COMPLETAR URL y commit probado]**.
  Contenido: `firmware/` (PlatformIO: entornos `sensor`, `calibracion`, `boiler`; copiar
  `include/config.example.h` a `include/config.h`), `web/` (Next.js; copiar `.env.example` a
  `.env.local`), `supabase/esquema.sql`. Versiones en la Tabla 5. Sin claves.
- **Anexo B. Imagen publicitaria**: **[COMPLETAR: archivo en la carpeta digital]**. Debe incluir el
  nombre del producto, el problema y para quién, las funciones principales y un llamado a la acción.
  Ideas: «Tu boiler, inteligente sin cambiarlo»; funciones: control desde el teléfono, rutinas,
  apagado automático ante fuga; foto real del prototipo.

---

## 10. Referencias

### 10.1 Bibliografía (sugerida; verificar versión y fecha de consulta)

1. Espressif Systems, *ESP32 Series Datasheet*, https://www.espressif.com **[versión y fecha]**.
2. Espressif Systems, *Arduino-ESP32 3.2.1, documentación LEDC y ADC*, https://docs.espressif.com/projects/arduino-esp32 **[fecha]**.
3. Hanwei Electronics, *MQ-6 Semiconductor Sensor for LPG, hoja de datos* **[fecha]**.
4. TowerPro, *MG996R / MG996R 360° servo, especificaciones* **[fecha]**.
5. OASIS, *MQTT Version 3.1.1*, 2014, https://docs.oasis-open.org/mqtt/mqtt/v3.1.1/mqtt-v3.1.1.html.
6. N. O'Leary, *PubSubClient 2.8*, https://github.com/knolleary/pubsubclient.
7. B. Blanchon, *ArduinoJson 7*, https://arduinojson.org.
8. EMQ Technologies, *EMQX Cloud Serverless, documentación*, https://docs.emqx.com **[fecha]**.
9. Vercel, *Next.js 15 Documentation*, https://nextjs.org/docs **[fecha]**.
10. Supabase, *Row Level Security y API*, https://supabase.com/docs **[fecha]**.
11. MQTT.js 5, https://github.com/mqttjs/MQTT.js.

### 10.2 Uso de IA (Tabla 10)

En las sesiones del 3 al 5 de diciembre de 2026 se usó **Claude Opus 5.5** (Anthropic), mediante
**Claude Code** en la aplicación de escritorio, con acceso a la carpeta del proyecto, a la placa por
puerto serie y a la terminal. Registros sugeridos (**[COMPLETAR con los prompts exactos y fragmentos
que el equipo quiera documentar; agregar también las sesiones anteriores en las que se generó el
firmware y la web, con su fecha y modelo]**):

| No. | Modelo y versión | Fecha | Prompt | Contexto adicional | Fragmento de salida |
| --- | --- | --- | --- | --- | --- |
| 1 | Claude Opus 5.5 (Claude Code) | 2026-12-03 | «Lee CLAUDE.md y empecemos con el paso 1: detecta el ESP32 y carga el entorno sensor» | CLAUDE.md del proyecto; placa conectada | Detectó el ESP32 en COM3 (CH340), diagnosticó el compilador incompleto y cargó `sensor`: «mv:2416 base:2431 ratio_x1000:993». |
| 2 | Claude Opus 5.5 | 2026-12-04 | «Ok, ahora sí vamos a calibrar…» | Fotos de la perilla y de la placa | Guio la calibración; diagnosticó el servo que no se detenía y cambió el paro a pulso neutro de 1500 µs. |
| 3 | Claude Opus 5.5 | 2026-12-04 | «Sí, sigamos» (configuración de la nube) | Capturas de HiveMQ | Al no haber plan gratuito en HiveMQ, propuso EMQX; configuró `.env.local`, probó credenciales, publicó en Vercel. |
| 4 | Claude Opus 5.5 | 2026-12-05 | Rúbrica del video + «Modifica el guión si es necesario y dime los pasos para hacer pruebas» | Rúbrica del video | Guion por momentos críticos; bajó el intervalo de publicación a 2 s; umbral de falla 400 mV; corrigió la carrera de respuestas en la app. |
| 5 | Claude Opus 5.5 | 2026-12-05 | Plantilla del reporte + «genera un markdown donde expliques todo el contexto…» | PDF de la plantilla | Este documento y la plantilla .docx. |

---

## Datos de referencia rápida

- App: https://boiler-iot.vercel.app · Broker: EMQX Cloud Serverless (us-east-1) · BD: Supabase.
- Estados: APAGADO, PILOTO, BAJO (MIN), MEDIO (centro de ENCENDIDO), ALTO (MAX).
- Calibración: pulsos 1000/2000/1500 µs; PILOTO 350, BAJO 850, MEDIO 1350, ALTO 2400 ms; FACTOR_CIERRE 1.00.
- Sensor: precalentamiento 120 s, línea base 30 s, alerta ≥ 1.5× × 3 lecturas, rearme < 1.2×, falla < 400 mV × 10 s.
- Publicación: estado cada 2 s; lectura al historial cada 60 s; keepalive 30 s; reconexión MQTT cada 5 s; ventana antirrepetición 120 s.
- Pines: servo GPIO 13, sensor GPIO 34 (ADC1), botón GPIO 0 (BOOT), LED GPIO 2.
- LED: fijo = MQTT; parpadeo lento = solo Wi-Fi; rápido = sin Wi-Fi; doble destello = alerta.
