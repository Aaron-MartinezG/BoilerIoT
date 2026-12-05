import { NextRequest, NextResponse } from "next/server";
import { iguales } from "@/lib/auth";
import { env } from "@/lib/env";
import { esEstado } from "@/lib/estados";
import { db, dispositivoId } from "@/lib/supabase";

export const runtime = "nodejs";

const ORIGENES = ["web", "rutina", "automatico", "local", "sistema"];

// Punto de entrada del ESP32 (HTTPS). Autenticación con token propio del dispositivo.
export async function POST(req: NextRequest) {
  const auth = req.headers.get("authorization") ?? "";
  const token = auth.startsWith("Bearer ") ? auth.slice(7) : "";
  if (!token || !iguales(token, env("DEVICE_TOKEN"))) {
    return NextResponse.json({ error: "no_autorizado" }, { status: 401 });
  }

  const texto = await req.text();
  if (texto.length > 2048) return NextResponse.json({ error: "demasiado_grande" }, { status: 400 });
  let ev: Record<string, unknown>;
  try {
    ev = JSON.parse(texto);
  } catch {
    return NextResponse.json({ error: "json_invalido" }, { status: 400 });
  }
  const tipo = ev.tipo;
  if (typeof tipo !== "string" || !/^[a-z_]{3,40}$/.test(tipo)) {
    return NextResponse.json({ error: "tipo_invalido" }, { status: 400 });
  }

  // Hora del dispositivo si tenía NTP; si no, la del servidor.
  const ts = Number(ev.ts);
  const tsDispositivo = ts > 1_700_000_000 ? new Date(ts * 1000).toISOString() : null;

  if (tipo === "lectura") {
    const { error } = await db().from("lecturas_gas").insert({
      dispositivo_id: dispositivoId(),
      ratio: Number(ev.ratio) || 0,
      mv: Number(ev.mv) || 0,
      estado: esEstado(ev.estado) ? ev.estado : null,
      ts_dispositivo: tsDispositivo,
    });
    if (error) return NextResponse.json({ error: error.message }, { status: 500 });
    return NextResponse.json({ ok: true }, { status: 201 });
  }

  const { tipo: _t, anterior, nuevo, origen, ts: _ts, ...resto } = ev;
  const { error } = await db().from("eventos").insert({
    dispositivo_id: dispositivoId(),
    tipo,
    estado_anterior: esEstado(anterior) ? anterior : null,
    estado_nuevo: esEstado(nuevo) ? nuevo : null,
    origen: typeof origen === "string" && ORIGENES.includes(origen) ? origen : "sistema",
    detalle: resto,
    ts_dispositivo: tsDispositivo,
  });
  if (error) return NextResponse.json({ error: error.message }, { status: 500 });
  return NextResponse.json({ ok: true }, { status: 201 });
}
