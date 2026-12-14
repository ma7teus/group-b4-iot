-- Migração (rodar uma vez, já rodada no projeto_b em 14/12/2026):
-- posições e eventos passam a guardar o id de public.atracoes, que é o que o ESP envia desde 11/12/2026.
--
-- Antes, museu.posicoes.setor_id e museu.eventos.setor_id apontavam para museu.setores (Entrada,
-- Arte Moderna...). Os ids antigos viram a atração mais próxima na planta, a mesma "ponte provisória"
-- que os dashboards do Grafana usavam. Sem chave estrangeira: public.atracoes é da turma e não muda
-- de estrutura; quem garante que o id existe é o site (banco.registrar_posicao e o formulário de eventos).
-- museu.setores, museu.obras e museu.beacons não são apagadas aqui; o site deixou de usá-las.

BEGIN;

CREATE TEMP TABLE ponte ON COMMIT DROP AS
SELECT DISTINCT ON (st.id) st.id AS setor_id, a.id AS atracao_id
FROM museu.setores st
JOIN public.atracoes a ON a.coordenada_x IS NOT NULL AND a.coordenada_y IS NOT NULL
ORDER BY st.id, (a.coordenada_x - st.x_pct)^2 + (a.coordenada_y - st.y_pct)^2;

ALTER TABLE museu.posicoes DROP CONSTRAINT IF EXISTS posicoes_setor_id_fkey;
ALTER TABLE museu.eventos  DROP CONSTRAINT IF EXISTS eventos_setor_id_fkey;

-- Até 10/12 o site só conhecia museu.setores; desde 11/12 o ESP já manda o id da atração.
UPDATE museu.posicoes p SET setor_id = ponte.atracao_id
FROM ponte WHERE p.setor_id = ponte.setor_id AND p.registrado_em < '2026-12-11 00:00-03';
UPDATE museu.eventos e SET setor_id = ponte.atracao_id
FROM ponte WHERE e.setor_id = ponte.setor_id;

ALTER TABLE museu.posicoes RENAME COLUMN setor_id TO atracao_id;
ALTER TABLE museu.eventos  RENAME COLUMN setor_id TO atracao_id;

COMMIT;
