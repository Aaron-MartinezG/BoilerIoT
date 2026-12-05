"use client";
import { useState } from "react";
import { ESTADOS_INTENSIDAD, Estado, MARCA_PERILLA } from "@/lib/estados";
import { textoEdad, useBoiler } from "@/hooks/useBoiler";

const TEXTO_SENSOR: Record<string, string> = {
  calentando: "Calentando (todavía no vigila)",
  calibrando: "Calibrando línea base",
  listo: "Vigilando",
  falla: "FALLA del sensor",
};

export default function Control() {
  const { dispositivo: d, edadS, enLinea, broker, conexion, pendiente, aviso, setAviso, enviar } = useBoiler();
  const [confirmarApagado, setConfirmarApagado] = useState(false);

  const ocupado = pendiente !== null;
  const estado = d?.estado;
  const puedeCambiar = !!d && enLinea && d.confirmado && !d.alerta && estado !== "APAGADO" && d.sensor !== "falla" && !ocupado;

  let razonBloqueo = "";
  if (!d) razonBloqueo = "Esperando el primer reporte del dispositivo.";
  else if (!enLinea) razonBloqueo = "Sin conexión con el dispositivo: no se puede confirmar ninguna orden.";
  else if (d.alerta) razonBloqueo = "Alerta de gas activa: solo se permite apagar.";
  else if (!d.confirmado) razonBloqueo = "Confirma primero el estado del dispositivo.";
  else if (estado === "APAGADO")
    razonBloqueo =
      "El calentador está APAGADO. Para volver a usarlo, una persona debe encender el piloto frente al aparato y registrarlo en el dispositivo (mantener 3 s el botón BOOT de la placa).";

  return (
    <>
      {/* ---------- Indicador de conexión y antigüedad del dato ---------- */}
      <div className={`conexion ${enLinea ? "ok" : "mal"}`} role="status">
        <span className="punto" aria-hidden />
        <span>
          {enLinea ? "Dispositivo en línea" : broker !== "conectado" ? "Sin conexión con el servidor" : conexion === "offline" ? "Dispositivo desconectado" : "Sin datos recientes"}
          {" · "}último dato {textoEdad(edadS)}
        </span>
      </div>

      {/* ---------- Alerta de fuga: prioridad máxima ---------- */}
      {d?.alerta && (
        <section className="alerta" role="alert" aria-live="assertive">
          {/* La tarjeta es idéntica para alerta real o simulada (el firmware sigue
              distinguiéndolas: una simulada se puede reconocer sin esperar al sensor). */}
          <h2>⚠ POSIBLE FUGA DE GAS</h2>
          <p><strong>El dispositivo ya cerró el paso de gas (APAGADO).</strong></p>
          <ol>
            <li>No enciendas ni apagues luces o aparatos eléctricos.</li>
            <li>No uses fuego ni fumes.</li>
            <li>Abre puertas y ventanas para ventilar.</li>
            <li>Cierra la llave del tanque o del medidor de gas.</li>
            <li>Sal del lugar y llama al 911 o a tu proveedor de gas desde fuera.</li>
          </ol>
          <button className="boton claro" disabled={ocupado || !enLinea} onClick={() => enviar("reconocer_alerta")}>
            Reconocer alerta
          </button>
          <p className="pequeno">Solo se puede reconocer cuando el sensor vuelve a niveles normales.</p>
        </section>
      )}

      {/* ---------- Estado confirmado ---------- */}
      <section className="tarjeta estado-principal" aria-labelledby="titulo-estado">
        <p id="titulo-estado" className="tenue">Estado confirmado por el dispositivo</p>
        <p className={`estado-grande ${!enLinea ? "viejo" : ""} e-${estado ?? "NINGUNO"}`}>{estado ?? "—"}</p>
        {estado && <p className="tenue">Perilla en: {MARCA_PERILLA[estado]}</p>}
        {!enLinea && d && <p className="advertencia">Este dato puede no ser el actual.</p>}
        {pendiente && (
          <p className="pendiente" role="status">
            ⏳ Solicitado: {pendiente.estado ?? pendiente.accion.replace("_", " ")} — esperando confirmación del dispositivo…
          </p>
        )}
        {aviso && (
          <p className={aviso.tipo === "error" ? "error" : "exito"} role="alert">
            {aviso.texto}{" "}
            <button className="enlace" onClick={() => setAviso(null)}>Cerrar</button>
          </p>
        )}
      </section>

      {/* ---------- Confirmación tras reinicio ---------- */}
      {d && !d.confirmado && (
        <section className="tarjeta aviso-reinicio">
          <h2>El dispositivo se reinició</h2>
          <p>
            El servo no informa su posición, así que el dispositivo no moverá nada hasta que confirmes.
            Estado guardado antes del reinicio: <strong>{d.estado}</strong>.
          </p>
          <div className="fila">
            <button className="boton" disabled={ocupado || !enLinea} onClick={() => enviar("confirmar_estado", d.estado)}>
              Confirmar {d.estado}
            </button>
            <button className="boton peligro" disabled={ocupado || !enLinea} onClick={() => setConfirmarApagado(true)}>
              Apagar
            </button>
          </div>
        </section>
      )}

      {/* ---------- Intensidad ---------- */}
      <section className="tarjeta" aria-labelledby="titulo-intensidad">
        <h2 id="titulo-intensidad">Intensidad</h2>
        <div className="rejilla-estados">
          {ESTADOS_INTENSIDAD.map((e: Estado) => (
            <button key={e} className={`boton-estado ${estado === e ? "actual" : ""}`}
              disabled={!puedeCambiar || estado === e} aria-pressed={estado === e}
              onClick={() => enviar("cambiar_estado", e)}>
              <span className="nombre">{e}</span>
              <span className="marca">{estado === e ? "✓ actual" : MARCA_PERILLA[e]}</span>
            </button>
          ))}
        </div>
        {razonBloqueo && <p className="tenue">{razonBloqueo}</p>}
      </section>

      {/* ---------- Apagado ---------- */}
      <button className="boton apagar" disabled={estado === "APAGADO" || ocupado || !d}
        onClick={() => setConfirmarApagado(true)}>
        APAGAR CALENTADOR
      </button>

      {confirmarApagado && (
        <div className="modal-fondo" role="dialog" aria-modal="true" aria-labelledby="titulo-modal">
          <div className="modal">
            <h2 id="titulo-modal">¿Apagar el calentador?</h2>
            <p>Se cerrará el paso de gas y se apagará el piloto.</p>
            <p><strong>No se podrá volver a encender desde la aplicación.</strong> Alguien tendrá que encender el piloto en persona.</p>
            {!enLinea && <p className="advertencia">El dispositivo no está en línea: la orden podría no llegar.</p>}
            <div className="fila">
              <button className="boton" onClick={() => setConfirmarApagado(false)}>Cancelar</button>
              <button className="boton peligro" onClick={() => { setConfirmarApagado(false); enviar("cambiar_estado", "APAGADO"); }}>
                Sí, apagar
              </button>
            </div>
          </div>
        </div>
      )}

      {/* ---------- Sensor ---------- */}
      <section className="tarjeta" aria-labelledby="titulo-sensor">
        <h2 id="titulo-sensor">Sensor de gas</h2>
        {d ? (
          <dl className="datos">
            <dt>Estado</dt><dd>{TEXTO_SENSOR[d.sensor] ?? d.sensor}</dd>
            <dt>Lectura relativa</dt><dd>{d.sensor === "listo" ? `${Number(d.ratio).toFixed(2)} × línea base` : "—"}</dd>
            <dt>Rutinas en el dispositivo</dt><dd>{d.rutinas}</dd>
            <dt>Señal wifi</dt><dd>{d.rssi} dBm</dd>
          </dl>
        ) : <p className="tenue">Sin datos.</p>}
        <p className="pequeno">Sensor sin calibración certificada: indica variación respecto a una línea base, no concentración. No sustituye a un detector de gas certificado.</p>
      </section>

      <details className="tarjeta">
        <summary>Pruebas del sistema</summary>
        <div className="fila">
          <button className="boton" disabled={ocupado || !enLinea} onClick={() => enviar("simular_fuga")}>Probar alerta de gas</button>
          <button className="boton" disabled={ocupado || !enLinea} onClick={() => enviar("recalibrar_sensor")}>Recalibrar sensor</button>
        </div>
        <p className="pequeno">Dispara la cadena completa de alerta: alerta → APAGADO automático → aviso.</p>
      </details>
    </>
  );
}
