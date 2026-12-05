"use client";
import { useState } from "react";

export default function Login() {
  const [password, setPassword] = useState("");
  const [error, setError] = useState("");
  const [enviando, setEnviando] = useState(false);

  async function entrar(e: React.FormEvent) {
    e.preventDefault();
    setEnviando(true);
    setError("");
    const r = await fetch("/api/login", {
      method: "POST",
      headers: { "Content-Type": "application/json" },
      body: JSON.stringify({ password }),
    });
    setEnviando(false);
    if (r.ok) window.location.href = "/";
    else setError("Contraseña incorrecta.");
  }

  return (
    <form onSubmit={entrar} className="tarjeta login">
      <h1>Boiler IoT</h1>
      <p className="tenue">Prototipo académico de control remoto del calentador.</p>
      <label htmlFor="pw">Contraseña</label>
      <input id="pw" type="password" autoComplete="current-password" value={password}
        onChange={(e) => setPassword(e.target.value)} required />
      {error && <p className="error" role="alert">{error}</p>}
      <button className="boton primario" disabled={enviando}>{enviando ? "Entrando…" : "Entrar"}</button>
    </form>
  );
}
