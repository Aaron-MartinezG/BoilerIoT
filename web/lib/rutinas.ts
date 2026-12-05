import { db, dispositivoId } from "./supabase";
import { publicar, topico } from "./mqttServidor";

export type FilaRutina = {
  id: string;
  hora: number;
  minuto: number;
  dias: number;
  estado_objetivo: string;
  activa: boolean;
};

// Publica la lista completa de rutinas activas como mensaje RETENIDO:
// el dispositivo la recibe aunque se conecte después.
export async function sincronizarRutinas(): Promise<{ version: number; publicado: boolean }> {
  const { data, error } = await db()
    .from("rutinas")
    .select("hora, minuto, dias, estado_objetivo")
    .eq("dispositivo_id", dispositivoId())
    .eq("activa", true)
    .order("hora")
    .order("minuto")
    .limit(16);
  if (error) throw error;
  const version = Math.floor(Date.now() / 1000);
  const mensaje = JSON.stringify({
    version,
    rutinas: (data ?? []).map((r) => ({ h: r.hora, m: r.minuto, dias: r.dias, estado: r.estado_objetivo })),
  });
  try {
    await publicar(topico("rutinas"), mensaje, true);
    return { version, publicado: true };
  } catch (e) {
    console.error("No se pudieron publicar las rutinas", e);
    return { version, publicado: false };
  }
}
