// Nombres idénticos en firmware, aplicación web y base de datos.
export const ESTADOS = ["APAGADO", "PILOTO", "BAJO", "MEDIO", "ALTO"] as const;
export type Estado = (typeof ESTADOS)[number];

// Estados que se pueden elegir desde la app (APAGADO tiene su propio botón).
export const ESTADOS_INTENSIDAD: Estado[] = ["PILOTO", "BAJO", "MEDIO", "ALTO"];

// Marca impresa en la perilla física.
export const MARCA_PERILLA: Record<Estado, string> = {
  APAGADO: "APAGADO",
  PILOTO: "PILOTO",
  BAJO: "MIN",
  MEDIO: "ENCENDIDO",
  ALTO: "MAX",
};

// SUPUESTO para la estimación de ahorro: consumo relativo de cada estado
// respecto a ALTO. Ajustar si el equipo mide el consumo real.
export const CONSUMO_RELATIVO: Record<Estado, number> = {
  APAGADO: 0,
  PILOTO: 0.05,
  BAJO: 0.35,
  MEDIO: 0.65,
  ALTO: 1,
};

export const ACCIONES = [
  "cambiar_estado",
  "confirmar_estado",
  "reconocer_alerta",
  "simular_fuga",
  "recalibrar_sensor",
  "ping",
] as const;
export type Accion = (typeof ACCIONES)[number];

export function esEstado(v: unknown): v is Estado {
  return typeof v === "string" && (ESTADOS as readonly string[]).includes(v);
}

// Traducción de los motivos de rechazo del firmware a lenguaje claro.
export const MOTIVOS: Record<string, string> = {
  ok: "Listo.",
  estado_sin_confirmar: "El dispositivo se reinició y espera que confirmes su estado.",
  alerta_de_gas_activa: "Hay una alerta de gas activa. Solo se permite apagar.",
  apagado_requiere_presencia:
    "El calentador está APAGADO. Encender el piloto requiere a una persona frente al aparato.",
  sensor_en_falla: "El sensor de gas falló. Por seguridad solo se permite apagar.",
  estado_invalido: "Estado no válido.",
  no_coincide_con_estado_guardado: "Ese no es el estado que el dispositivo tenía guardado.",
  gas_aun_elevado: "El sensor todavía detecta gas. Ventila y vuelve a intentarlo.",
  comando_expirado: "La orden llegó demasiado tarde y se descartó. Inténtalo de nuevo.",
  accion_desconocida: "Acción no reconocida por el dispositivo.",
  ocupado: "El dispositivo está ocupado. Inténtalo de nuevo.",
  sin_alerta: "No hay alerta activa.",
  ya_confirmado: "El estado ya estaba confirmado.",
  requiere_presencia_fisica: "Esta acción solo puede hacerse en el dispositivo.",
};
