-- Navegador do Museu · Grupo B4
-- Tudo fica no schema "museu", para não misturar com as tabelas das práticas
-- (produtos, vendas...) que estão no mesmo banco projeto_b.

CREATE SCHEMA IF NOT EXISTS museu;
SET search_path TO museu;

-- Atrações e obras ficam nas tabelas oficiais da turma, public.atracoes e public.obra (o site só lê e
-- adiciona linhas; a estrutura delas não muda). Aqui, "atracao_id" é sempre o id de public.atracoes,
-- sem chave estrangeira para não mexer na tabela da turma: o site confere o id antes de gravar.
-- Banco criado antes de 14/12/2026: rode o migracao_atracoes.sql.

-- Eventos com horário marcado; o fim gera "encerra em 30 minutos"
CREATE TABLE IF NOT EXISTS eventos (
  id           SERIAL PRIMARY KEY,
  titulo       TEXT NOT NULL,
  atracao_id   INT,                             -- id de public.atracoes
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

-- Posições recebidas pelo MQTT (museu/{id}/posicao, a cada 2 min); base dos dashboards
CREATE TABLE IF NOT EXISTS posicoes (
  id              BIGSERIAL PRIMARY KEY,
  dispositivo_id  TEXT NOT NULL REFERENCES dispositivos(id) ON DELETE CASCADE,
  atracao_id      INT,                           -- id de public.atracoes onde o navegador estava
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
