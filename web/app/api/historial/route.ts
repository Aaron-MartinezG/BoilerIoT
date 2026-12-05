import { NextRequest, NextResponse } from "next/server";
import { exigirSesion } from "@/lib/auth";
import { CONSUMO_RELATIVO, ESTADOS, Estado, esEstado } from "@/lib/estados";
import { db, dispositivoId } from "@/lib/supabase";

export const runtime = "nodejs";

type Fila = {
  id: number;
  tipo: string;
  estado_anterior: string | null;
  estado_nuevo: string | null;
  origen: string;
  detalle: Record<string, unknown>;
  ts_dispositivo: string | null;
  ts_servidor: string;
};

const momento = (f: Fila) => new Date(f.ts_dispositivo ?? f.ts_servidor).getTime();
const TIPOS_CAMBIO = ["estado_cambiado", "piloto_registrado_localmente"];

export async function GET(req: NextRequest) {
  const no = await exigirSesion(req);
  if (no) return no;

  const dias = Math.min(Math.max(Number(req.nextUrl.searchParams.get("dias")) || 7, 1), 90);
  const ahora = Date.now();
  const desde = new Date(ahora - dias * 86_400_000).toISOString();
  const id = dispositivoId();

  const [eventos, cambios, previo, lecturas] = await Promise.all([
    db().from("eventos").select("*").eq("dispositivo_id", id).gte("ts_servidor", desde)
      .order("ts_servidor", { ascending: false }).limit(300),
    db().from("eventos").select("*").eq("dispositivo_id", id).in("tipo", TIPOS_CAMBIO)
      .gte("ts_servidor", desde).order("ts_servidor", { ascending: true }).limit(5000),
    db().from("eventos").select("*").eq("dispositivo_id", id).in("tipo", TIPOS_CAMBIO)
      .lt("ts_servidor", desde).order("ts_servidor", { ascending: false }).limit(1),
    db().from("lecturas_gas").select("ratio, mv, ts_servidor").eq("dispositivo_id", id)
      .gte("ts_servidor", desde).order("ts_servidor", { ascending: true }).limit(2000),
  ]);
  const error = eventos.error ?? cambios.error ?? previo.error ?? lecturas.error;
  if (error) return NextResponse.json({ error: error.message }, { status: 500 });

  // ---- Tiempo en cada estado ----
  const segundos: Record<Estado, number> = { APAGADO: 0, PILOTO: 0, BAJO: 0, MEDIO: 0, ALTO: 0 };
  const inicio = ahora - dias * 86_400_000;
  const anterior = (previo.data as Fila[])[0];
  let estadoActual: Estado | null = anterior && esEstado(anterior.estado_nuevo) ? anterior.estado_nuevo : null;
  let t0 = inicio;
  for (const f of cambios.data as Fila[]) {
    const t = Math.max(momento(f), inicio);
    if (estadoActual) segundos[estadoActual] += (t - t0) / 1000;
    if (esEstado(f.estado_nuevo)) estadoActual = f.estado_nuevo;
    t0 = t;
  }
  if (estadoActual) segundos[estadoActual] += (ahora - t0) / 1000;

  // ---- Acciones automáticas frente a manuales ----
  const conteo = { manual: 0, automatico: 0 };
  for (const f of cambios.data as Fila[]) {
    if (f.origen === "rutina" || f.origen === "automatico") conteo.automatico++;
    else conteo.manual++;
  }

  // ---- Estimación de consumo (supuesto: factores de CONSUMO_RELATIVO) ----
  const total = ESTADOS.reduce((s, e) => s + segundos[e], 0);
  const equivalenteAlto = ESTADOS.reduce((s, e) => s + segundos[e] * CONSUMO_RELATIVO[e], 0);
  const consumoRelativo = total > 0 ? equivalenteAlto / total : null; // 1 = ALTO todo el tiempo

  return NextResponse.json({
    dias,
    segundosPorEstado: segundos,
    segundosRegistrados: total,
    acciones: conteo,
    consumoRelativo,
    eventos: eventos.data,
    lecturas: lecturas.data,
  });
}
