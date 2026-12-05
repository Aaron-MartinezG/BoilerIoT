import { NextRequest, NextResponse } from "next/server";
import { exigirSesion } from "@/lib/auth";
import { ESTADOS_INTENSIDAD, Estado } from "@/lib/estados";
import { sincronizarRutinas } from "@/lib/rutinas";
import { db, dispositivoId } from "@/lib/supabase";

export const runtime = "nodejs";

export async function GET(req: NextRequest) {
  const no = await exigirSesion(req);
  if (no) return no;
  const { data, error } = await db()
    .from("rutinas")
    .select("id, hora, minuto, dias, estado_objetivo, activa")
    .eq("dispositivo_id", dispositivoId())
    .order("hora")
    .order("minuto");
  if (error) return NextResponse.json({ error: error.message }, { status: 500 });
  return NextResponse.json({ rutinas: data });
}

export async function POST(req: NextRequest) {
  const no = await exigirSesion(req);
  if (no) return no;
  const b = (await req.json().catch(() => ({}))) as Record<string, unknown>;
  const hora = Number(b.hora), minuto = Number(b.minuto), dias = Number(b.dias);
  const estado = b.estado as Estado;
  const valido =
    Number.isInteger(hora) && hora >= 0 && hora <= 23 &&
    Number.isInteger(minuto) && minuto >= 0 && minuto <= 59 &&
    Number.isInteger(dias) && dias >= 1 && dias <= 127 &&
    ESTADOS_INTENSIDAD.includes(estado);
  if (!valido) return NextResponse.json({ error: "datos_invalidos" }, { status: 400 });

  const { count } = await db()
    .from("rutinas")
    .select("id", { count: "exact", head: true })
    .eq("dispositivo_id", dispositivoId())
    .eq("activa", true);
  if ((count ?? 0) >= 16) return NextResponse.json({ error: "maximo_16_rutinas" }, { status: 400 });

  const { error } = await db()
    .from("rutinas")
    .insert({ dispositivo_id: dispositivoId(), hora, minuto, dias, estado_objetivo: estado, activa: true });
  if (error) return NextResponse.json({ error: error.message }, { status: 500 });
  return NextResponse.json(await sincronizarRutinas());
}
