import { NextRequest, NextResponse } from "next/server";
import { exigirSesion } from "@/lib/auth";
import { env } from "@/lib/env";
import { topico } from "@/lib/mqttServidor";

export const runtime = "nodejs";

// Entrega al navegador (ya autenticado) la credencial de SOLO LECTURA del broker.
export async function GET(req: NextRequest) {
  const no = await exigirSesion(req);
  if (no) return no;
  return NextResponse.json(
    {
      url: env("MQTT_WS_URL"),
      username: env("MQTT_WEB_USER"),
      password: env("MQTT_WEB_PASSWORD"),
      topicos: { estado: topico("estado"), conexion: topico("conexion"), respuesta: topico("respuesta") },
    },
    { headers: { "Cache-Control": "no-store" } },
  );
}
