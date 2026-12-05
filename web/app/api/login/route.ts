import { NextRequest, NextResponse } from "next/server";
import { iguales } from "@/lib/auth";
import { env } from "@/lib/env";
import { COOKIE_SESION, DURACION_SESION_S, crearSesion } from "@/lib/sesion";

export const runtime = "nodejs";

export async function POST(req: NextRequest) {
  const { password } = (await req.json().catch(() => ({}))) as { password?: string };
  if (typeof password !== "string" || !iguales(password, env("APP_PASSWORD"))) {
    await new Promise((r) => setTimeout(r, 800)); // frena intentos por fuerza bruta
    return NextResponse.json({ error: "contrasena_incorrecta" }, { status: 401 });
  }
  const res = NextResponse.json({ ok: true });
  res.cookies.set(COOKIE_SESION, await crearSesion(), {
    httpOnly: true,
    secure: process.env.NODE_ENV === "production",
    sameSite: "strict",
    path: "/",
    maxAge: DURACION_SESION_S,
  });
  return res;
}
