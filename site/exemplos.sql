-- Dados de EXEMPLO para testar o site. Rode depois do schema.sql.
-- Apaga tudo do schema museu antes de inserir.
SET search_path TO museu;
TRUNCATE posicoes, sessoes, visitantes, dispositivos, eventos, obras, beacons, setores RESTART IDENTITY CASCADE;

-- x_pct, y_pct: posição na planta em % (0, 0 = canto noroeste), no mesmo sistema de public.atracoes.
-- Nomes com até 12 letras: o ePaper não quebra linha.
INSERT INTO setores (nome, ala, x_pct, y_pct, raio) VALUES
  ('Entrada', 'Central', 50, 88, 20),
  ('Arte Moderna', 'Leste', 78, 45, 30),
  ('Ciências', 'Oeste', 22, 45, 30),
  ('Auditório', 'Oeste', 22, 78, 20);

-- x_pct, y_pct da obra: posição na planta, perto do setor. Vazia = usa a do setor.
INSERT INTO obras (setor_id, nome, curiosidades, x_pct, y_pct) VALUES
  (2, 'Abaporu', ARRAY['Pintado por Tarsila do Amaral em 1928.', 'Inspirou o Manifesto Antropófago.'], 74, 40),
  (2, 'Operários', ARRAY['Tarsila pintou 51 rostos de trabalhadores.'], 82, 50),
  (3, 'Pêndulo', ARRAY['Mostra que a Terra gira: o plano do balanço muda devagar ao longo do dia.'], 18, 40),
  (3, 'Telescópio', ARRAY['Galileu usou um parecido para ver as luas de Júpiter.', 'Aumentava só 20 vezes.'], 26, 50);

-- O primeiro UUID é o do beacon usado na Prática 3; os outros são inventados.
INSERT INTO beacons (identificador, setor_id, tipo, rssi_1m) VALUES
  ('C4:4F:33:1A:07:B2', 1, 'wifi', -45),
  ('fda50693-a4e2-4fb1-afcf-c6eb07647825', 2, 'ble', -59),
  ('e2c56db5-dffb-48d2-b060-d0f5a71096e0', 3, 'ble', -59),
  ('74278bda-b644-4520-8f0c-720eaf059935', 3, 'ble', -61);

INSERT INTO eventos (titulo, setor_id, inicio, duracao_min) VALUES
  ('Visita guiada: Arte Moderna', 2, date_trunc('day', now()) + interval '1 day 15 hours', 45),
  ('Oficina infantil de óptica', 3, date_trunc('day', now()) + interval '2 days 10 hours 30 minutes', 90),
  ('Palestra de encerramento: Retratos do Rio', 4, date_trunc('day', now()) + interval '4 days 17 hours', 60);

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

INSERT INTO posicoes (dispositivo_id, setor_id, registrado_em) VALUES
  ('NAV-02', 2, now() - interval '1 minute'),
  ('NAV-03', 3, now() - interval '6 minutes'),
  ('NAV-01', 1, now() - interval '2 minutes');
