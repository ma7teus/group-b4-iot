-- Navegador do Museu · Grupo B4 · tabela usada pelo Node-RED (aba "1 - Avisos")
-- Rode uma vez no Beekeeper Studio (ou psql), depois do schema.sql. Pode rodar de novo, não apaga nada.
--
-- Cada aviso que vai para o ePaper (museu/{id}/aviso) é gravado aqui. A restrição UNIQUE (sessao_id, chave)
-- é o que impede o aviso de se repetir: o Node-RED faz INSERT ... ON CONFLICT DO NOTHING e só publica no
-- MQTT quando o INSERT realmente criou a linha. Como a chave vale por sessão (visita), ao devolver o
-- navegador e emprestar de novo os avisos voltam a ser liberados, sem precisar ouvir museu/{id}/fim.
--
-- O exemplos.sql continua funcionando: o TRUNCATE ... CASCADE dele também esvazia esta tabela.

SET search_path TO museu;

CREATE TABLE IF NOT EXISTS avisos (
  id              BIGSERIAL PRIMARY KEY,
  sessao_id       INT  NOT NULL REFERENCES sessoes(id) ON DELETE CASCADE,
  dispositivo_id  TEXT NOT NULL,
  tipo            TEXT NOT NULL,                 -- evento | amigo | encerra | bateria | ajuda | geral
  chave           TEXT NOT NULL,                 -- ex.: evento|3  ·  amigo|NAV-01|2  ·  encerra|3
  texto           TEXT NOT NULL,                 -- já no idioma do visitante
  enviado_em      TIMESTAMPTZ NOT NULL DEFAULT now(),
  UNIQUE (sessao_id, chave)
);
CREATE INDEX IF NOT EXISTS avisos_recentes ON avisos (enviado_em DESC);
