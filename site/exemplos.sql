-- Dados de EXEMPLO para testar o site. Rode depois do schema.sql.
-- Apaga tudo do schema museu antes de inserir.
SET search_path TO museu;
TRUNCATE posicoes, sessoes, visitantes, dispositivos, eventos RESTART IDENTITY CASCADE;

-- Atrações e obras vêm de public.atracoes e public.obra (da turma): este arquivo não mexe nelas.
-- Os ids abaixo são de public.atracoes: 1 Galáxia, 2 Egito, 3 Safari, 15 Planetas.

INSERT INTO eventos (titulo, atracao_id, inicio, duracao_min) VALUES
  ('Visita guiada: Egito', 2, date_trunc('day', now()) + interval '1 day 15 hours', 45),
  ('Oficina de telescópios', 15, date_trunc('day', now()) + interval '2 days 10 hours 30 minutes', 90),
  ('Palestra: Via Láctea', 1, date_trunc('day', now()) + interval '4 days 17 hours', 60);

INSERT INTO dispositivos (id, mac, bateria, ultimo_contato, ativo) VALUES
  ('NAV-01', '24:6F:28:A1:00:01', 86, now() - interval '2 minutes', TRUE),
  ('NAV-02', '24:6F:28:A1:00:02', 41, now() - interval '1 minute', TRUE),
  ('NAV-03', '24:6F:28:A1:00:03', 12, now() - interval '6 minutes', TRUE),
  ('NAV-04', '24:6F:28:A1:00:04', NULL, now() - interval '2 days', FALSE),
  ('NAV-05', '24:6F:28:A1:00:05', 95, now() - interval '3 minutes', TRUE);

INSERT INTO visitantes (nome, idioma, grupo, criado_em) VALUES
  ('Ana Souza', 'pt', 'Família Souza', now() - interval '95 minutes'),
  ('Tom Becker', 'en', NULL, now() - interval '40 minutes'),
  ('Lucía Pérez', 'es', NULL, now() - interval '180 minutes'),
  ('Bruno Souza', 'pt', 'Família Souza', now() - interval '94 minutes');

INSERT INTO sessoes (visitante_id, dispositivo_id, inicio, fim) VALUES
  (1, 'NAV-02', now() - interval '95 minutes', NULL),
  (2, 'NAV-03', now() - interval '40 minutes', NULL),
  (3, 'NAV-01', now() - interval '180 minutes', now() - interval '70 minutes'),
  (4, 'NAV-01', now() - interval '94 minutes', NULL);

INSERT INTO posicoes (dispositivo_id, atracao_id, registrado_em) VALUES
  ('NAV-02', 2, now() - interval '1 minute'),
  ('NAV-03', 3, now() - interval '6 minutes'),
  ('NAV-01', 15, now() - interval '2 minutes');
