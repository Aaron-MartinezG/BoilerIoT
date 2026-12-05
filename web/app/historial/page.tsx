"use client";
import { useEffect, useState } from "react";
import { ESTADOS, Estado } from "@/lib/estados";

type Evento = {
  id: number; tipo: string; estado_anterior: string | null; estado_nuevo: string | null;
  origen: string; detalle: Record<string, unknown>; ts_dispositivo: string | null; ts_servidor: string;
};
type Datos = {
  dias: number;
  segundosPorEstado: Record<Estado, number>;
  segundosRegistrados: number;
  acciones: { manual: number; automatico: number };
  consumoRelativo: number | null;
  eventos: Evento[];
};

const TIPOS: Record<string, string> = {
  estado_cambiado: "Cambio de estado",
  piloto_registrado_localmente: "Piloto registrado en el dispositivo",
  comando_enviado: "Orden enviada desde la app",
  comando_rechazado: "Orden rechazada por el dispositivo",
  alerta_gas: "ALERTA DE GAS",
  alerta_reconocida: "Alerta reconocida",
  rutina_ejecutada: "Rutina ejecutada",
  rutina_omitida: "Rutina omitida",
  rutinas_actualizadas: "Rutinas actualizadas",
  arranque: "Dispositivo encendido / reiniciado",
  estado_confirmado: "Estado confirmado tras reinicio",
  sensor_listo: "Sensor listo",
  falla_sensor: "Falla del sensor",
  recalibracion_sensor: "Recalibración del sensor",
};

function horas(s: number) {
  if (s < 3600) return `${Math.round(s / 60)} min`;
  return `${(s / 3600).toFixed(1)} h`;
}

function resumen(e: Evento) {
  if (e.estado_anterior || e.estado_nuevo) return `${e.estado_anterior ?? "?"} → ${e.estado_nuevo ?? "?"}`;
  const d = e.detalle ?? {};
  const partes = [d.solicitado, d.estado, d.accion, d.motivo].filter(Boolean);
  return partes.join(" · ");
}

export default function Historial() {
  const [dias, setDias] = useState(7);
  const [datos, setDatos] = useState<Datos | null>(null);
  const [error, setError] = useState("");

  useEffect(() => {
    setError("");
    fetch(`/api/historial?dias=${dias}`, { cache: "no-store" })
      .then((r) => (r.ok ? r.json() : Promise.reject()))
      .then(setDatos)
      .catch(() => setError("No se pudo cargar el historial."));
  }, [dias]);

  const total = datos?.segundosRegistrados ?? 0;
  const acciones = datos ? datos.acciones.manual + datos.acciones.automatico : 0;

  return (
    <>
      <h1>Historial</h1>
      <div className="fila" role="group" aria-label="Periodo">
        {[1, 7, 30].map((n) => (
          <button key={n} className={`boton ${dias === n ? "primario" : ""}`} aria-pressed={dias === n} onClick={() => setDias(n)}>
            {n === 1 ? "24 h" : `${n} días`}
          </button>
        ))}
      </div>
      {error && <p className="error">{error}</p>}

      {datos && (
        <>
          <section className="tarjeta">
            <h2>Tiempo en cada estado</h2>
            {total === 0 ? <p className="tenue">Aún no hay cambios de estado registrados.</p> : (
              <ul className="barras">
                {ESTADOS.map((e) => {
                  const s = datos.segundosPorEstado[e];
                  const pct = (100 * s) / total;
                  return (
                    <li key={e}>
                      <span className="etiqueta">{e}</span>
                      <span className="barra"><span className={`relleno e-${e}`} style={{ width: `${pct}%` }} /></span>
                      <span className="valor">{horas(s)} ({pct.toFixed(0)} %)</span>
                    </li>
                  );
                })}
              </ul>
            )}
          </section>

          <section className="tarjeta">
            <h2>Resumen</h2>
            <dl className="datos">
              <dt>Cambios automáticos (rutinas y alertas)</dt>
              <dd>{datos.acciones.automatico}{acciones ? ` (${Math.round((100 * datos.acciones.automatico) / acciones)} %)` : ""}</dd>
              <dt>Cambios manuales (app y dispositivo)</dt>
              <dd>{datos.acciones.manual}</dd>
              <dt>Consumo estimado frente a ALTO todo el tiempo</dt>
              <dd>{datos.consumoRelativo === null ? "—" : `${Math.round(datos.consumoRelativo * 100)} % (ahorro ≈ ${Math.round((1 - datos.consumoRelativo) * 100)} %)`}</dd>
            </dl>
            <p className="pequeno">La estimación usa factores de consumo supuestos por estado (PILOTO 5 %, BAJO 35 %, MEDIO 65 %, ALTO 100 %), no mediciones.</p>
          </section>

          <section className="tarjeta">
            <h2>Bitácora</h2>
            <ul className="bitacora">
              {datos.eventos.map((e) => (
                <li key={e.id} className={e.tipo === "alerta_gas" ? "critico" : ""}>
                  <time dateTime={e.ts_dispositivo ?? e.ts_servidor}>
                    {new Date(e.ts_dispositivo ?? e.ts_servidor).toLocaleString("es-MX", { dateStyle: "short", timeStyle: "short" })}
                  </time>
                  <span className="tipo">{TIPOS[e.tipo] ?? e.tipo}</span>
                  <span className="tenue">{resumen(e)} · {e.origen}</span>
                </li>
              ))}
            </ul>
          </section>
        </>
      )}
      <form action="/api/logout" method="post" onSubmit={async (ev) => { ev.preventDefault(); await fetch("/api/logout", { method: "POST" }); window.location.href = "/login"; }}>
        <button className="boton">Cerrar sesión</button>
      </form>
    </>
  );
}
