import { NextRequest, NextResponse } from "next/server";
import { exigirSesion } from "@/lib/auth";
import { sincronizarRutinas } from "@/lib/rutinas";
import { db, dispositivoId } from "@/lib/supabase";

export const runtime = "nodejs";

type Ctx = { params: Promise<{ id: string }> };

export async function PATCH(req: NextRequest, { params }: Ctx) {
  const no = await exigirSesion(req);
  if (no) return no;
  const { id } = await params;
  const { activa } = (await req.json().catch(() => ({}))) as { activa?: boolean };
  if (typeof activa !== "boolean") return NextResponse.json({ error: "datos_invalidos" }, { status: 400 });
  const { error } = await db().from("rutinas").update({ activa }).eq("id", id).eq("dispositivo_id", dispositivoId());
  if (error) return NextResponse.json({ error: error.message }, { status: 500 });
  return NextResponse.json(await sincronizarRutinas());
}

export async function DELETE(req: NextRequest, { params }: Ctx) {
  const no = await exigirSesion(req);
  if (no) return no;
  const { id } = await params;
  const { error } = await db().from("rutinas").delete().eq("id", id).eq("dispositivo_id", dispositivoId());
  if (error) return NextResponse.json({ error: error.message }, { status: 500 });
  return NextResponse.json(await sincronizarRutinas());
}
