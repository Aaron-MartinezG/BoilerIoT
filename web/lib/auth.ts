import { NextRequest, NextResponse } from "next/server";
import { createHash, timingSafeEqual } from "node:crypto";
import { COOKIE_SESION, verificarSesion } from "./sesion";

export async function exigirSesion(req: NextRequest): Promise<NextResponse | null> {
  const ok = await verificarSesion(req.cookies.get(COOKIE_SESION)?.value);
  return ok ? null : NextResponse.json({ error: "no_autenticado" }, { status: 401 });
}

// Comparación en tiempo constante (sobre hashes para igualar longitudes).
export function iguales(a: string, b: string): boolean {
  const ha = createHash("sha256").update(a).digest();
  const hb = createHash("sha256").update(b).digest();
  return timingSafeEqual(ha, hb);
}
