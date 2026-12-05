# Boiler IoT — prototipo académico

Dispositivo de adaptación (retrofit) que gira la perilla de un calentador de gas LP
existente, con monitoreo de gas, rutinas en el dispositivo y aplicación web.

**Prototipo académico.** No es un producto certificado, no sustituye a un detector
de gas certificado y se prueba sobre una válvula de demostración sin gas conectado.

| Carpeta | Contenido |
| --- | --- |
| `firmware/` | Proyecto PlatformIO (VS Code) con tres entornos: `sensor`, `calibracion` y `boiler` |
| `firmware/include/config.example.h` | Copiar como `config.h` y llenar wifi, MQTT y calibración |
| `supabase/esquema.sql` | Tablas, índices, RLS y retención |
| `web/` | Aplicación web Next.js para Vercel |

La guía paso a paso está en el documento "Guía de armado".

## Tópicos MQTT (`boiler/<DEVICE_ID>/...`)

| Tópico | Publica | Suscribe | Retenido |
| --- | --- | --- | --- |
| `estado` | dispositivo | navegador | sí |
| `conexion` (`online`/`offline`, última voluntad) | dispositivo | navegador | sí |
| `respuesta` | dispositivo | navegador | no |
| `comando` | backend | dispositivo | no |
| `rutinas` | backend | dispositivo | sí |

## Acciones de `comando`

`cambiar_estado`, `confirmar_estado`, `reconocer_alerta`, `simular_fuga`,
`recalibrar_sensor`, `ping`. No existe ninguna acción para encender el piloto:
salir de `APAGADO` solo es posible en el dispositivo: botón BOOT mantenido 3 s o consola serial.
