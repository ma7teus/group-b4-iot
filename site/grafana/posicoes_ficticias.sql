-- Navegador do Museu · posições FICTÍCIAS para testar os dashboards do Grafana.
--
-- Gera uma posição por minuto para NAV-01, NAV-02, NAV-03 e NAV-05 nos últimos 7 dias, das 9h às 17h.
-- Usa as atrações oficiais (public.atracoes): cada visita começa e termina na Galáxia e passa por 3 a 5
-- atrações entre Egito, Planetas e Fósseis. Há mais visitas às 10-11h e às 14-15h, e às 15h Fósseis atrai
-- mais gente (palestra). Rode depois do schema.sql e do exemplos.sql.
--
-- ATENÇÃO: antes de gerar, apaga as posições desses 4 navegadores nos últimos 7 dias, inclusive as reais.
-- Pode rodar de novo: o resultado é sempre o mesmo para o mesmo dia (setseed).

DO $$
DECLARE
  navs        TEXT[] := ARRAY['NAV-01', 'NAV-02', 'NAV-03', 'NAV-05'];
  nav         TEXT;
  hall        INT;
  galeria     INT;
  ciencias    INT;
  auditorio   INT;
  hoje        DATE := (now() AT TIME ZONE 'America/Sao_Paulo')::date;
  dia         DATE;
  t           TIMESTAMPTZ;  -- relógio da simulação
  limite      TIMESTAMPTZ;  -- 17h do dia, ou agora, se for hoje
  em_visita   BOOLEAN;      -- navegador emprestado agora (pode estar no meio de uma visita)
  plano_setor INT[];
  plano_min   INT[];
  passos      INT;
  setor       INT;
  anterior    INT;
  hora        INT;
  r           DOUBLE PRECISION;
  i           INT;
BEGIN
  PERFORM setseed(0.42);

  -- Os nomes das variáveis vêm da primeira versão (setores Entrada, Arte Moderna, Ciências, Auditório)
  SELECT id INTO hall      FROM public.atracoes WHERE nome = 'Galáxia';
  SELECT id INTO galeria   FROM public.atracoes WHERE nome = 'Egito';
  SELECT id INTO ciencias  FROM public.atracoes WHERE nome = 'Planetas';
  SELECT id INTO auditorio FROM public.atracoes WHERE nome = 'Fosseis';
  IF hall IS NULL OR galeria IS NULL OR ciencias IS NULL OR auditorio IS NULL THEN
    RAISE EXCEPTION 'Faltam atrações em public.atracoes (Galáxia, Egito, Planetas, Fosseis)';
  END IF;

  DELETE FROM museu.posicoes
  WHERE dispositivo_id = ANY (navs)
    AND registrado_em >= (hoje - 6)::timestamp AT TIME ZONE 'America/Sao_Paulo';

  FOREACH nav IN ARRAY navs LOOP
    em_visita := EXISTS (SELECT 1 FROM museu.sessoes WHERE dispositivo_id = nav AND fim IS NULL);

    FOR dia IN SELECT generate_series(hoje - 6, hoje, interval '1 day')::date LOOP
      t := (dia + time '09:00') AT TIME ZONE 'America/Sao_Paulo' + random() * interval '30 minutes';
      limite := least((dia + time '17:00') AT TIME ZONE 'America/Sao_Paulo', now());

      WHILE t < limite LOOP
        -- Planeja a visita: Galáxia, 3 a 5 atrações sem repetir a anterior, Galáxia
        hora := extract(hour FROM t AT TIME ZONE 'America/Sao_Paulo');
        plano_setor := ARRAY[hall];
        plano_min   := ARRAY[2 + floor(random() * 3)::int];
        anterior    := hall;
        passos      := 3 + floor(random() * 3)::int;
        FOR i IN 1..passos LOOP
          r := random();
          IF hora = 15 THEN  -- palestra em Fósseis
            setor := CASE WHEN r < 0.25 THEN galeria WHEN r < 0.45 THEN ciencias ELSE auditorio END;
          ELSE
            setor := CASE WHEN r < 0.45 THEN galeria WHEN r < 0.80 THEN ciencias ELSE auditorio END;
          END IF;
          IF setor = anterior THEN
            setor := CASE setor WHEN galeria THEN ciencias WHEN ciencias THEN auditorio ELSE galeria END;
          END IF;
          plano_setor := plano_setor || setor;
          plano_min   := plano_min || CASE setor
                           WHEN galeria  THEN 8 + floor(random() * 15)::int
                           WHEN ciencias THEN 6 + floor(random() * 13)::int
                           ELSE 10 + floor(random() * 19)::int
                         END;
          anterior := setor;
        END LOOP;
        plano_setor := plano_setor || hall;
        plano_min   := plano_min || (1 + floor(random() * 2)::int);

        -- Visita que passaria do limite: só o navegador emprestado hoje fica no meio dela
        IF t + (SELECT sum(m) FROM unnest(plano_min) m) * interval '1 minute' > limite
           AND NOT (em_visita AND dia = hoje) THEN
          EXIT;
        END IF;

        FOR i IN 1..array_length(plano_setor, 1) LOOP
          INSERT INTO museu.posicoes (dispositivo_id, atracao_id, registrado_em)
          SELECT nav, plano_setor[i], t + m * interval '1 minute'
          FROM generate_series(0, plano_min[i] - 1) m
          WHERE t + m * interval '1 minute' < limite;
          t := t + plano_min[i] * interval '1 minute';
        END LOOP;

        -- Intervalo até o próximo visitante: curto nos horários de pico
        hora := extract(hour FROM t AT TIME ZONE 'America/Sao_Paulo');
        t := t + CASE WHEN hora IN (10, 11, 14, 15) THEN 3 + random() * 8 ELSE 15 + random() * 30 END
                 * interval '1 minute';
      END LOOP;
    END LOOP;
  END LOOP;

  -- Como no site: cada posição atualiza o último contato do navegador
  UPDATE museu.dispositivos d
  SET ultimo_contato = (SELECT max(p.registrado_em) FROM museu.posicoes p WHERE p.dispositivo_id = d.id)
  WHERE d.id = ANY (navs);
END $$;
