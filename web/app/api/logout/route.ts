import { NextResponse } from "next/server";
import { COOKIE_SESION } from "@/lib/sesion";

export async function POST() {
  const res = NextResponse.json({ ok: true });
  res.cookies.delete(COOKIE_SESION);
  return res;
}
