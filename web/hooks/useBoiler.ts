"use client";
import { useCallback, useEffect, useRef, useState } from "react";
import type { MqttClient } from "mqtt";
import { Accion, Estado, MOTIVOS } from "@/lib/estados";

export type EstadoDispositivo = {
  estado: Estado;
  confirmado: boolean;
  alerta: boolean;
  alerta_simulada: boolean;
  sensor: "calentando" | "calibrando" | "listo" | "falla";
  ratio: number;
  mv: number;
  linea_base_mv: number;
  rssi: number;
  rutinas: number;
  rutinas_version: number;
  hora_sincronizada: boolean;
  ts: number;
  uptime_s: number;
  eventos_pendientes: number;
};

export type Pendiente = { id: string; accion: Accion; estado?: Estado; desde: number };
export type Aviso = { tipo: "error" | "ok"; texto: string } | null;

const LIMITE_DATO_VIEJO_S = 75; // > 2 latidos de 30 s
const TIEMPO_ESPERA_MS = 20_000;

// Aplica la respuesta de la placa a la orden pendiente.
function crearAplicarRespuesta(
  setPendiente: (p: Pendiente | null) => void,
  setAviso: (a: Aviso) => void,
) {
  return (p: Pendiente, r: { ok: boolean; motivo: string }) => {
    if (!r.ok) {
      setPendiente(null);
      setAviso({ tipo: "error", texto: MOTIVOS[r.motivo] ?? `Rechazado: ${r.motivo}` });
    } else if (p.accion !== "cambiar_estado") {
      setPendiente(null);
      setAviso({ tipo: "ok", texto: "El dispositivo confirmó la acción." });
    }
  };
}

export function useBoiler() {
  const [dispositivo, setDispositivo] = useState<EstadoDispositivo | null>(null);
  const [recibido, setRecibido] = useState<number>(0);
  const [conexion, setConexion] = useState<"online" | "offline" | "desconocida">("desconocida");
  const [broker, setBroker] = useState<"conectando" | "conectado" | "desconectado">("conectando");
  const [pendiente, setPendiente] = useState<Pendiente | null>(null);
  const [aviso, setAviso] = useState<Aviso>(null);
  const [ahora, setAhora] = useState(() => Date.now());
  const pendienteRef = useRef<Pendiente | null>(null);
  pendienteRef.current = pendiente;
  // Respuestas recibidas por id. La placa puede responder ANTES de que termine el
  // fetch a /api/comando (p. ej. confirmar no mueve el servo): se guardan aquí.
  const respuestasRef = useRef(new Map<string, { ok: boolean; motivo: string }>());
  const aplicarRespuesta = crearAplicarRespuesta(setPendiente, setAviso);

  // Reloj para la antigüedad del dato
  useEffect(() => {
    const t = setInterval(() => setAhora(Date.now()), 1000);
    return () => clearInterval(t);
  }, []);

  // Conexión de SOLO LECTURA al broker por WebSockets
  useEffect(() => {
    let cliente: MqttClient | null = null;
    let cancelado = false;
    (async () => {
      const r = await fetch("/api/mqtt-credenciales", { cache: "no-store" });
      if (r.status === 401) {
        window.location.href = "/login";
        return;
      }
      if (!r.ok) {
        setBroker("desconectado");
        return;
      }
      const cred = await r.json();
      const mqtt = (await import("mqtt")).default;
      if (cancelado) return;
      cliente = mqtt.connect(cred.url, {
        username: cred.username,
        password: cred.password,
        clientId: `web-${Math.random().toString(16).slice(2, 10)}`,
        reconnectPeriod: 5000,
        connectTimeout: 10_000,
        clean: true,
      });
      cliente.on("connect", () => {
        setBroker("conectado");
        cliente!.subscribe([cred.topicos.estado, cred.topicos.conexion, cred.topicos.respuesta], { qos: 1 });
      });
      cliente.on("close", () => setBroker("desconectado"));
      cliente.on("reconnect", () => setBroker("conectando"));
      cliente.on("message", (topico, carga) => {
        const texto = carga.toString();
        if (topico === cred.topicos.conexion) {
          setConexion(texto === "online" ? "online" : "offline");
        } else if (topico === cred.topicos.estado) {
          try {
            const d = JSON.parse(texto) as EstadoDispositivo;
            setDispositivo(d);
            setRecibido(Date.now());
            const p = pendienteRef.current;
            if (p && p.accion === "cambiar_estado" && p.estado === d.estado && d.confirmado) setPendiente(null);
            if (p && p.accion === "confirmar_estado" && d.confirmado) {
              setPendiente(null);
              setAviso({ tipo: "ok", texto: "El dispositivo confirmó la acción." });
            }
          } catch {}
        } else if (topico === cred.topicos.respuesta) {
          try {
            const r = JSON.parse(texto) as { id: string; ok: boolean; motivo: string };
            const mapa = respuestasRef.current;
            mapa.set(r.id, { ok: r.ok, motivo: r.motivo });
            if (mapa.size > 50) mapa.delete(mapa.keys().next().value as string);
            const p = pendienteRef.current;
            if (!p || p.id !== r.id) return;
            aplicarRespuesta(p, r);
          } catch {}
        }
      });
    })();
    return () => {
      cancelado = true;
      cliente?.end(true);
    };
  }, []);

  // Tiempo de espera de una orden sin respuesta
  useEffect(() => {
    if (!pendiente) return;
    const restante = pendiente.desde + TIEMPO_ESPERA_MS - Date.now();
    const t = setTimeout(() => {
      if (pendienteRef.current?.id === pendiente.id) {
        setPendiente(null);
        setAviso({
          tipo: "error",
          texto: "El dispositivo no confirmó la orden. Revisa su conexión; el estado mostrado es el último reportado.",
        });
      }
    }, Math.max(restante, 0));
    return () => clearTimeout(t);
  }, [pendiente]);

  const enviar = useCallback(async (accion: Accion, estado?: Estado) => {
    setAviso(null);
    const r = await fetch("/api/comando", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ accion, estado }),
    });
    if (r.status === 401) {
      window.location.href = "/login";
      return;
    }
    const d = await r.json().catch(() => ({}));
    if (!r.ok) {
      setAviso({ tipo: "error", texto: d.error === "broker_no_disponible" ? "No se pudo contactar al broker." : "No se pudo enviar la orden." });
      return;
    }
    const p: Pendiente = { id: d.id, accion, estado, desde: Date.now() };
    pendienteRef.current = p;
    setPendiente(p);
    const temprana = respuestasRef.current.get(d.id);
    if (temprana) aplicarRespuesta(p, temprana);
  }, []);

  // Antigüedad: hora del dispositivo si está sincronizada; si no, la de llegada.
  const edadS = dispositivo
    ? dispositivo.hora_sincronizada && dispositivo.ts > 0
      ? Math.max(0, ahora / 1000 - dispositivo.ts)
      : (ahora - recibido) / 1000
    : null;
  const enLinea = broker === "conectado" && conexion === "online" && edadS !== null && edadS < LIMITE_DATO_VIEJO_S;

  return { dispositivo, edadS, enLinea, conexion, broker, pendiente, aviso, setAviso, enviar };
}

export function textoEdad(s: number | null): string {
  if (s === null) return "sin datos";
  if (s < 10) return "ahora";
  if (s < 60) return `hace ${Math.round(s)} s`;
  if (s < 3600) return `hace ${Math.round(s / 60)} min`;
  if (s < 86400) return `hace ${Math.round(s / 3600)} h`;
  return `hace ${Math.round(s / 86400)} días`;
}
