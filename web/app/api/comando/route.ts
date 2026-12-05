import { NextRequest, NextResponse } from "next/server";
import { randomUUID } from "node:crypto";
import { exigirSesion } from "@/lib/auth";
import { ACCIONES, Accion, esEstado } from "@/lib/estados";
import { publicar, topico } from "@/lib/mqttServidor";
import { db, dispositivoId } from "@/lib/supabase";

export const runtime = "nodejs";

// El navegador NO puede publicar en el broker. Las órdenes pasan por aquí,
// con sesión válida, y el backend las publica con su propia credencial.
// La decisión final (qué transición se permite) la toma el firmware.
export async function POST(req: NextRequest) {
  const no = await exigirSesion(req);
  if (no) return no;

  const cuerpo = (await req.json().catch(() => ({}))) as { accion?: string; estado?: string };
  const accion = cuerpo.accion as Accion;
  if (!ACCIONES.includes(accion)) return NextResponse.json({ error: "accion_invalida" }, { status: 400 });
  const necesitaEstado = accion === "cambiar_estado" || accion === "confirmar_estado";
  if (necesitaEstado && !esEstado(cuerpo.estado)) {
    return NextResponse.json({ error: "estado_invalido" }, { status: 400 });
  }

  const id = randomUUID();
  const mensaje = {
    id,
    accion,
    ...(necesitaEstado ? { estado: cuerpo.estado } : {}),
    ts: Math.floor(Date.now() / 1000), // antirrepetición en el firmware
  };

  try {
    await publicar(topico("comando"), JSON.stringify(mensaje), false);
  } catch (e) {
    console.error(e);
    return NextResponse.json({ error: "broker_no_disponible" }, { status: 502 });
  }

  // Bitácora de lo SOLICITADO (lo CONFIRMADO lo registra el dispositivo).
  await db()
    .from("eventos")
    .insert({
      dispositivo_id: dispositivoId(),
      tipo: "comando_enviado",
      origen: "web",
      detalle: mensaje,
    })
    .then(({ error }) => error && console.error(error));

  return NextResponse.json({ id });
}
