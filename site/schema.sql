-- Navegador do Museu · Grupo B4
-- Tudo fica no schema "museu", para não misturar com as tabelas das práticas
-- (produtos, vendas...) que estão no mesmo banco projeto_b.

CREATE SCHEMA IF NOT EXISTS museu;
SET search_path TO museu;

-- Setores do museu (salas, alas ou áreas)
CREATE TABLE IF NOT EXISTS setores (
  id     SERIAL PRIMARY KEY,
  nome   TEXT NOT NULL UNIQUE,
  ala    TEXT
);
-- Posição do setor na planta, em porcentagem (0 a 100), no mesmo sistema de
-- public.atracoes (coordenada_x, coordenada_y). Fica vazia até alguém preencher.
-- ADD COLUMN IF NOT EXISTS também atualiza um banco criado antes destas colunas.
ALTER TABLE setores ADD COLUMN IF NOT EXISTS x_pct NUMERIC(5,2) CHECK (x_pct BETWEEN 0 AND 100);
ALTER TABLE setores ADD COLUMN IF NOT EXISTS y_pct NUMERIC(5,2) CHECK (y_pct BETWEEN 0 AND 100);
-- Raio em metros: o ESP só lista os setores a essa distância da posição dele (docs/ux.md)
ALTER TABLE setores ADD COLUMN IF NOT EXISTS raio SMALLINT NOT NULL DEFAULT 30 CHECK (raio > 0);

-- Beacons BLE e roteadores WiFi usados para descobrir o setor do visitante
CREATE TABLE IF NOT EXISTS beacons (
  id             SERIAL PRIMARY KEY,
  identificador  TEXT NOT NULL UNIQUE,           -- BLE: UUID do beacon (getProximityUUID)
                                                 -- WiFi: BSSID do roteador (AA:BB:CC:DD:EE:FF)
  setor_id  INT NOT NULL REFERENCES setores(id) ON DELETE CASCADE,
  tipo      TEXT NOT NULL CHECK (tipo IN ('ble', 'wifi')),
  rssi_1m   SMALLINT                             -- RSSI medido a 1 m
);

-- Obras de cada setor. O ePaper mostra o nome numa linha só (até 12 letras) e uma curiosidade por vez.
CREATE TABLE IF NOT EXISTS obras (
  id            SERIAL PRIMARY KEY,
  setor_id      INT NOT NULL REFERENCES setores(id) ON DELETE CASCADE,
  nome          TEXT NOT NULL CHECK (char_length(nome) <= 12),
  curiosidades  TEXT[] NOT NULL DEFAULT '{}'
);
-- Posição da obra na planta (mesmo sistema dos setores). Vazia = usa a posição do setor.
ALTER TABLE obras ADD COLUMN IF NOT EXISTS x_pct NUMERIC(5,2) CHECK (x_pct BETWEEN 0 AND 100);
ALTER TABLE obras ADD COLUMN IF NOT EXISTS y_pct NUMERIC(5,2) CHECK (y_pct BETWEEN 0 AND 100);

-- Eventos com horário marcado; o fim gera "encerra em 30 minutos"
CREATE TABLE IF NOT EXISTS eventos (
  id           SERIAL PRIMARY KEY,
  titulo       TEXT NOT NULL,
  setor_id     INT REFERENCES setores(id) ON DELETE SET NULL,
  inicio       TIMESTAMPTZ NOT NULL,
  duracao_min  SMALLINT NOT NULL DEFAULT 60 CHECK (duracao_min > 0)
);

-- Navegadores (ESP32 + ePaper)
CREATE TABLE IF NOT EXISTS dispositivos (
  id              TEXT PRIMARY KEY,              -- NAV-01, usado no tópico MQTT
  mac             CHAR(17) UNIQUE,
  bateria         SMALLINT CHECK (bateria BETWEEN 0 AND 100),
  ultimo_contato  TIMESTAMPTZ,
  ativo           BOOLEAN NOT NULL DEFAULT TRUE  -- FALSE = em manutenção
);

-- Visitantes cadastrados na recepção
CREATE TABLE IF NOT EXISTS visitantes (
  id         SERIAL PRIMARY KEY,
  nome       TEXT NOT NULL,
  idioma     CHAR(2) NOT NULL DEFAULT 'pt',
  grupo      TEXT,                               -- mesmo grupo = "o dispositivo de Fulano está perto"
  criado_em  TIMESTAMPTZ NOT NULL DEFAULT now()
);

-- Empréstimo de um navegador a um visitante
CREATE TABLE IF NOT EXISTS sessoes (
  id              SERIAL PRIMARY KEY,
  visitante_id    INT NOT NULL REFERENCES visitantes(id),
  dispositivo_id  TEXT NOT NULL REFERENCES dispositivos(id),
  inicio          TIMESTAMPTZ NOT NULL DEFAULT now(),
  fim             TIMESTAMPTZ                    -- NULL = ainda com o visitante
);
-- Um navegador só pode estar com um visitante por vez
CREATE UNIQUE INDEX IF NOT EXISTS sessao_ativa_por_dispositivo
  ON sessoes (dispositivo_id) WHERE fim IS NULL;

-- Posições recebidas pelo MQTT (museu/{id}/scan); base dos dashboards
CREATE TABLE IF NOT EXISTS posicoes (
  id              BIGSERIAL PRIMARY KEY,
  dispositivo_id  TEXT NOT NULL REFERENCES dispositivos(id) ON DELETE CASCADE,
  setor_id        INT REFERENCES setores(id) ON DELETE SET NULL,
  registrado_em   TIMESTAMPTZ NOT NULL DEFAULT now()
);
CREATE INDEX IF NOT EXISTS posicoes_recentes ON posicoes (dispositivo_id, registrado_em DESC);

-- Onde o museu fica no mapa. O canto "inicio" é o ponto (0%, 0%) da planta e o "fim" é (100%, 100%),
-- então trocar os cantos também gira ou espelha a planta. Uma linha só: mude com UPDATE.
CREATE TABLE IF NOT EXISTS planta (
  id          SMALLINT PRIMARY KEY DEFAULT 1 CHECK (id = 1),
  lat_inicio  DOUBLE PRECISION NOT NULL,
  lon_inicio  DOUBLE PRECISION NOT NULL,
  lat_fim     DOUBLE PRECISION NOT NULL,
  lon_fim     DOUBLE PRECISION NOT NULL
);
-- Valor inicial: retângulo de uns 60 m (norte-sul) por 80 m (leste-oeste) centrado no ponto que o
-- teste de geolocalização gravou em public.device_locations. Inicio = canto noroeste, fim = sudeste.
INSERT INTO planta (id, lat_inicio, lon_inicio, lat_fim, lon_fim)
VALUES (1, -22.97983, -43.23329, -22.98037, -43.23251)
ON CONFLICT (id) DO NOTHING;

-- Porcentagem da planta -> latitude e longitude (para o mapa do Grafana). Exemplo:
--   SELECT nome, museu.planta_lat(coordenada_y) AS latitude, museu.planta_lon(coordenada_x) AS longitude
--   FROM public.atracoes;
CREATE OR REPLACE FUNCTION planta_lat(y_pct NUMERIC) RETURNS DOUBLE PRECISION
LANGUAGE sql STABLE AS $$
  SELECT lat_inicio + (y_pct / 100.0) * (lat_fim - lat_inicio) FROM museu.planta WHERE id = 1
$$;
CREATE OR REPLACE FUNCTION planta_lon(x_pct NUMERIC) RETURNS DOUBLE PRECISION
LANGUAGE sql STABLE AS $$
  SELECT lon_inicio + (x_pct / 100.0) * (lon_fim - lon_inicio) FROM museu.planta WHERE id = 1
$$;
