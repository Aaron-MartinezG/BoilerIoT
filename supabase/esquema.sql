-- =====================================================================
--  Esquema de base de datos — Boiler IoT (prototipo académico)
--  Ejecutar completo en Supabase > SQL Editor > New query > Run.
-- =====================================================================

-- Estados con nombres idénticos al firmware y a la aplicación web.
do $$ begin
  create type estado_boiler as enum ('APAGADO', 'PILOTO', 'BAJO', 'MEDIO', 'ALTO');
exception when duplicate_object then null; end $$;

create table if not exists dispositivos (
  id          text primary key,              -- igual a DEVICE_ID
  nombre      text not null,
  creado_en   timestamptz not null default now()
);

-- Bitácora de eventos (cambios de estado, alertas, rutinas, reinicios...).
create table if not exists eventos (
  id               bigint generated always as identity primary key,
  dispositivo_id   text not null references dispositivos(id) on delete cascade,
  tipo             text not null check (tipo ~ '^[a-z_]{3,40}$'),
  estado_anterior  estado_boiler,
  estado_nuevo     estado_boiler,
  origen           text not null default 'sistema'
                   check (origen in ('web', 'rutina', 'automatico', 'local', 'sistema')),
  detalle          jsonb not null default '{}'::jsonb,
  ts_dispositivo   timestamptz,               -- hora del ESP32 (NTP); null si no estaba sincronizado
  ts_servidor      timestamptz not null default now()
);
create index if not exists eventos_disp_ts on eventos (dispositivo_id, ts_servidor desc);
create index if not exists eventos_disp_tipo_ts on eventos (dispositivo_id, tipo, ts_servidor);

-- Lecturas periódicas del sensor (una cada 10 min).
create table if not exists lecturas_gas (
  id               bigint generated always as identity primary key,
  dispositivo_id   text not null references dispositivos(id) on delete cascade,
  ratio            real not null,            -- lectura / línea base (adimensional)
  mv               integer not null,         -- voltaje en AO del sensor
  estado           estado_boiler,
  ts_dispositivo   timestamptz,
  ts_servidor      timestamptz not null default now()
);
create index if not exists lecturas_disp_ts on lecturas_gas (dispositivo_id, ts_servidor desc);

-- Rutinas: la app las edita aquí y las publica al dispositivo, que guarda su copia.
create table if not exists rutinas (
  id               uuid primary key default gen_random_uuid(),
  dispositivo_id   text not null references dispositivos(id) on delete cascade,
  hora             smallint not null check (hora between 0 and 23),
  minuto           smallint not null check (minuto between 0 and 59),
  dias             smallint not null check (dias between 1 and 127),  -- bit0=domingo ... bit6=sábado
  estado_objetivo  estado_boiler not null check (estado_objetivo <> 'APAGADO'),
  activa           boolean not null default true,
  creada_en        timestamptz not null default now()
);

-- Seguridad: RLS activado SIN políticas => la clave pública (anon) no puede
-- leer ni escribir nada. Solo el backend, con service_role, accede.
alter table dispositivos  enable row level security;
alter table eventos       enable row level security;
alter table lecturas_gas  enable row level security;
alter table rutinas       enable row level security;

-- Los proyectos nuevos de Supabase no dan permisos automáticos sobre tablas creadas
-- por SQL (ni a service_role): sin esto la API responde "permission denied".
-- Solo service_role; anon y authenticated siguen sin acceso.
grant select, insert, update, delete on dispositivos, eventos, lecturas_gas, rutinas to service_role;
grant usage, select on all sequences in schema public to service_role;

-- Retención: lecturas 90 días, eventos 1 año. Ejecuta esto a mano de vez en
-- cuando o prográmalo con pg_cron (Database > Extensions > pg_cron).
create or replace function limpiar_datos_viejos() returns void language sql as $$
  delete from lecturas_gas where ts_servidor < now() - interval '90 days';
  delete from eventos      where ts_servidor < now() - interval '365 days';
$$;

-- Registro del prototipo (cambia el id si usas otro DEVICE_ID).
insert into dispositivos (id, nombre) values ('boiler-01', 'Prototipo — válvula de demostración')
on conflict (id) do nothing;
