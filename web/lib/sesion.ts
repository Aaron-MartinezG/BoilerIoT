// Sesión firmada con HMAC-SHA256 (Web Crypto: funciona en middleware y en Node).
export const COOKIE_SESION = "boiler_sesion";
export const DURACION_SESION_S = 7 * 24 * 60 * 60;

const enc = new TextEncoder();

async function clave(): Promise<CryptoKey> {
  const secreto = process.env.SESSION_SECRET;
  if (!secreto || secreto.length < 32) throw new Error("SESSION_SECRET debe tener 32+ caracteres");
  return crypto.subtle.importKey("raw", enc.encode(secreto), { name: "HMAC", hash: "SHA-256" }, false, [
    "sign",
    "verify",
  ]);
}

function aBase64Url(bytes: Uint8Array): string {
  let s = "";
  bytes.forEach((b) => (s += String.fromCharCode(b)));
  return btoa(s).replace(/\+/g, "-").replace(/\//g, "_").replace(/=+$/, "");
}

function deBase64Url(s: string): Uint8Array {
  const b = atob(s.replace(/-/g, "+").replace(/_/g, "/"));
  const out = new Uint8Array(b.length);
  for (let i = 0; i < b.length; i++) out[i] = b.charCodeAt(i);
  return out;
}

export async function crearSesion(): Promise<string> {
  const expira = Math.floor(Date.now() / 1000) + DURACION_SESION_S;
  const datos = `v1.${expira}`;
  const firma = new Uint8Array(await crypto.subtle.sign("HMAC", await clave(), enc.encode(datos)));
  return `${datos}.${aBase64Url(firma)}`;
}

export async function verificarSesion(token: string | undefined): Promise<boolean> {
  if (!token) return false;
  const partes = token.split(".");
  if (partes.length !== 3 || partes[0] !== "v1") return false;
  const expira = Number(partes[1]);
  if (!Number.isFinite(expira) || expira < Date.now() / 1000) return false;
  try {
    const firma = deBase64Url(partes[2]);
    return await crypto.subtle.verify(
      "HMAC",
      await clave(),
      firma as unknown as ArrayBuffer,
      enc.encode(`${partes[0]}.${partes[1]}`),
    );
  } catch {
    return false;
  }
}
