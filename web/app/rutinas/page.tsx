"use client";
import { useCallback, useEffect, useState } from "react";
import { ESTADOS_INTENSIDAD, Estado } from "@/lib/estados";
import { useBoiler } from "@/hooks/useBoiler";

type Rutina = { id: string; hora: number; minuto: number; dias: number; estado_objetivo: Estado; activa: boolean };

// bit0 = domingo ... bit6 = sábado (igual que tm_wday en el ESP32)
const DIAS = [
  { bit: 1, corto: "D", largo: "Domingo" },
  { bit: 2, corto: "L", largo: "Lunes" },
  { bit: 4, corto: "M", largo: "Martes" },
  { bit: 8, corto: "M", largo: "Miércoles" },
  { bit: 16, corto: "J", largo: "Jueves" },
  { bit: 32, corto: "V", largo: "Viernes" },
  { bit: 64, corto: "S", largo: "Sábado" },
];

function textoDias(m: number) {
  if (m === 127) return "Todos los días";
  if (m === 62) return "Lunes a viernes";
  if (m === 65) return "Fines de semana";
  return DIAS.filter((d) => m & d.bit).map((d) => d.largo.slice(0, 3)).join(", ");
}
const dosDigitos = (n: number) => String(n).padStart(2, "0");

export default function Rutinas() {
  const { dispositivo } = useBoiler();
  const [rutinas, setRutinas] = useState<Rutina[]>([]);
  const [hora, setHora] = useState("06:30");
  const [dias, setDias] = useState(62);
  const [estado, setEstado] = useState<Estado>("MEDIO");
  const [mensaje, setMensaje] = useState("");

  const cargar = useCallback(async () => {
    const r = await fetch("/api/rutinas", { cache: "no-store" });
    if (r.ok) setRutinas((await r.json()).rutinas);
  }, []);
  useEffect(() => { cargar(); }, [cargar]);

  async function tras(r: Response) {
    const d = await r.json().catch(() => ({}));
    if (!r.ok) setMensaje(d.error === "maximo_16_rutinas" ? "Máximo 16 rutinas activas." : "No se pudo guardar.");
    else setMensaje(d.publicado ? "Guardado y enviado al dispositivo." : "Guardado, pero no se pudo enviar al dispositivo. Se reintentará en el siguiente cambio.");
    cargar();
  }

  async function agregar(e: React.FormEvent) {
    e.preventDefault();
    const [h, m] = hora.split(":").map(Number);
    await tras(await fetch("/api/rutinas", {
      method: "POST", headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ hora: h, minuto: m, dias, estado }),
    }));
  }

  const activas = rutinas.filter((r) => r.activa).length;

  return (
    <>
      <h1>Rutinas</h1>
      <p className="tenue">
        Las rutinas se guardan <strong>en el dispositivo</strong> y se cumplen aunque se pierda internet.
        Si a la hora programada el calentador está en APAGADO, la rutina se omite: el sistema nunca enciende el piloto.
      </p>
      {dispositivo && (
        <p className={dispositivo.rutinas === activas ? "exito" : "advertencia"}>
          El dispositivo tiene {dispositivo.rutinas} rutina(s); aquí hay {activas} activa(s).
          {dispositivo.rutinas !== activas && " Se sincronizan cuando el dispositivo se conecta."}
        </p>
      )}

      <ul className="lista">
        {rutinas.length === 0 && <li className="tenue">Aún no hay rutinas.</li>}
        {rutinas.map((r) => (
          <li key={r.id} className={`tarjeta rutina ${r.activa ? "" : "inactiva"}`}>
            <div>
              <p className="hora">{dosDigitos(r.hora)}:{dosDigitos(r.minuto)} → {r.estado_objetivo}</p>
              <p className="tenue">{textoDias(r.dias)}{r.activa ? "" : " · desactivada"}</p>
            </div>
            <div className="fila">
              <button className="boton" onClick={async () => tras(await fetch(`/api/rutinas/${r.id}`, {
                method: "PATCH", headers: { "Content-Type": "application/json" }, body: JSON.stringify({ activa: !r.activa }),
              }))}>{r.activa ? "Desactivar" : "Activar"}</button>
              <button className="boton peligro" onClick={async () => {
                if (confirm("¿Eliminar esta rutina?")) tras(await fetch(`/api/rutinas/${r.id}`, { method: "DELETE" }));
              }}>Eliminar</button>
            </div>
          </li>
        ))}
      </ul>

      <form className="tarjeta" onSubmit={agregar}>
        <h2>Nueva rutina</h2>
        <label htmlFor="hora">Hora</label>
        <input id="hora" type="time" value={hora} onChange={(e) => setHora(e.target.value)} required />
        <fieldset>
          <legend>Días</legend>
          <div className="dias">
            {DIAS.map((d) => (
              <label key={d.bit} className={`dia ${dias & d.bit ? "sel" : ""}`} title={d.largo}>
                <input type="checkbox" checked={!!(dias & d.bit)} aria-label={d.largo}
                  onChange={() => setDias(dias ^ d.bit)} />
                {d.corto}
              </label>
            ))}
          </div>
        </fieldset>
        <label htmlFor="estado">Cambiar a</label>
        <select id="estado" value={estado} onChange={(e) => setEstado(e.target.value as Estado)}>
          {ESTADOS_INTENSIDAD.map((e) => <option key={e} value={e}>{e}</option>)}
        </select>
        <button className="boton primario" disabled={dias === 0}>Agregar rutina</button>
        {mensaje && <p role="status">{mensaje}</p>}
      </form>
    </>
  );
}
