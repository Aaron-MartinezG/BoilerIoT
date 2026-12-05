"use client";
import Link from "next/link";
import { usePathname } from "next/navigation";

const ENLACES = [
  { href: "/", texto: "Control" },
  { href: "/rutinas", texto: "Rutinas" },
  { href: "/historial", texto: "Historial" },
];

export default function Navegacion() {
  const ruta = usePathname();
  if (ruta === "/login") return null;
  return (
    <nav className="nav" aria-label="Secciones">
      {ENLACES.map((e) => (
        <Link key={e.href} href={e.href} className="nav-item" aria-current={ruta === e.href ? "page" : undefined}>
          {e.texto}
        </Link>
      ))}
    </nav>
  );
}
