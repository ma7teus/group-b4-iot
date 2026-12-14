# Dashboards do Grafana

Dois dashboards que leem o schema `museu` do banco da aula (`projeto_b`).

| Arquivo | Dashboard | Painéis |
|---|---|---|
| `operacao_ao_vivo.json` | Operação ao vivo (últimas 6 h, atualiza a cada 10 s) | Planta do museu, Bateria, Navegadores |
| `analise_visitacao.json` | Análise da visitação (últimos 7 dias) | Navegadores na atração por hora do dia, Tempo médio em cada atração |
| `posicoes_ficticias.sql` | — | Gera 7 dias de posições de teste para NAV-01, 02, 03 e 05 |

## Antes de importar

1. Rode o `schema.sql` (cria a tabela `planta` e as funções `planta_lat`/`planta_lon`; banco antigo: `migracao_atracoes.sql`).
2. Para testar sem o ESP: `exemplos.sql` e depois `grafana/posicoes_ficticias.sql`. Ele apaga as posições desses 4 navegadores nos últimos 7 dias, inclusive as reais.
3. No Grafana precisa existir uma fonte de dados PostgreSQL apontando para `postgresql.janks.dev.br:5432`, banco `projeto_b`, usuário `iot`, TLS `require` (a senha é a do `config.py`).

## Importar

Dashboards → New → Import → envie o JSON → em "PostgreSQL (projeto_b)" escolha a fonte de dados → Import.

Os dois já estão importados no Grafana Cloud do grupo (`merrylilac3011.grafana.net`), com a fonte de dados `projeto_b (museu)`.

## Como cada painel funciona

- **Planta do museu** (Geomap): atrações de `public.atracoes`, com o círculo maior onde há mais navegadores emprestados agora; obras de `public.obra`; azul = última posição do ESP pelo WiFi (`public.device_locations`). A posição vem das porcentagens da planta convertidas pelos cantos de `museu.planta`. Para mover o museu no mapa, mude a `planta`; para mover uma atração, mude a `coordenada_x`/`coordenada_y` dela.
- **Bateria**: valor atual de cada navegador ativo, com as faixas do site (vermelho abaixo de 30%, verde a partir de 75%).
- **Navegadores**: situação, com quem está, atração atual, bateria e tempo sem contato (vermelho a partir de 3 min).
- **Navegadores na atração por hora do dia**: tabela colorida como um heatmap. Cada célula é quantos navegadores ficaram na atração ao mesmo tempo, em média, naquela hora.
- **Tempo médio em cada atração**: duração média de uma passagem pela atração. A passagem termina quando o navegador muda de atração ou some por mais de 10 min.

As posições fictícias só cobrem horários que já passaram. Para ver navegadores espalhados pela planta no "ao vivo", rode o `posicoes_ficticias.sql` de novo durante o horário do museu (9h às 17h).
