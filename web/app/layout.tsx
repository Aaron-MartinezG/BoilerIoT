import type { Metadata, Viewport } from "next";
import Navegacion from "@/components/Navegacion";
import "./globals.css";

export const metadata: Metadata = {
  title: "Boiler IoT",
  description: "Control remoto y monitoreo del calentador — prototipo académico",
};

export const viewport: Viewport = { width: "device-width", initialScale: 1, themeColor: "#0f172a" };

export default function RootLayout({ children }: { children: React.ReactNode }) {
  return (
    <html lang="es">
      <body>
        <main className="contenedor">{children}</main>
        <Navegacion />
      </body>
    </html>
  );
}
