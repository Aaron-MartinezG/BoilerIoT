import { createClient, SupabaseClient } from "@supabase/supabase-js";
import { env } from "./env";

// Cliente de servidor con service_role. NUNCA importar desde un componente "use client".
let cliente: SupabaseClient | null = null;

export function db(): SupabaseClient {
  if (!cliente) {
    cliente = createClient(env("SUPABASE_URL"), env("SUPABASE_SERVICE_ROLE_KEY"), {
      auth: { persistSession: false, autoRefreshToken: false },
    });
  }
  return cliente;
}

export function dispositivoId(): string {
  return env("DEVICE_ID");
}
