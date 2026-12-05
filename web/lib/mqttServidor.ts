import mqtt from "mqtt";
import { randomBytes } from "node:crypto";
import { env } from "./env";

export function topico(sufijo: "estado" | "conexion" | "comando" | "rutinas" | "respuesta"): string {
  return `boiler/${env("DEVICE_ID")}/${sufijo}`;
}

// En Vercel (sin servidor permanente) cada publicación abre y cierra la conexión.
export async function publicar(topicoDestino: string, mensaje: string, retener = false): Promise<void> {
  const cliente = await mqtt.connectAsync(env("MQTT_URL"), {
    username: env("MQTT_BACKEND_USER"),
    password: env("MQTT_BACKEND_PASSWORD"),
    clientId: `backend-${randomBytes(4).toString("hex")}`,
    connectTimeout: 8000,
    reconnectPeriod: 0,
    clean: true,
  });
  try {
    await cliente.publishAsync(topicoDestino, mensaje, { qos: 1, retain: retener });
  } finally {
    await cliente.endAsync();
  }
}
