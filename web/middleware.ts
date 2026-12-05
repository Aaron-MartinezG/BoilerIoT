import { NextRequest, NextResponse } from "next/server";
import { COOKIE_SESION, verificarSesion } from "./lib/sesion";

export async function middleware(req: NextRequest) {
  const ok = await verificarSesion(req.cookies.get(COOKIE_SESION)?.value);
  if (ok) return NextResponse.next();
  if (req.nextUrl.pathname.startsWith("/api/")) {
    return NextResponse.json({ error: "no_autenticado" }, { status: 401 });
  }
  const url = req.nextUrl.clone();
  url.pathname = "/login";
  url.search = "";
  return NextResponse.redirect(url);
}

// Rutas públicas: login, la API del dispositivo (usa su propio token) y archivos estáticos.
export const config = {
  matcher: ["/((?!login|api/login|api/dispositivo|_next/static|_next/image|favicon.ico).*)"],
};
