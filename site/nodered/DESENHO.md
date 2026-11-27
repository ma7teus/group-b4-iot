# Node-RED do Navegador do Museu · desenho dos pipelines

Este documento mostra **de onde até onde** cada pipeline vai, quais tópicos MQTT já existem (README do site) e quais são novos. Os padrões vêm das aulas: `mqtt in → change → postgresql → function → mqtt out`, Last Will `desconectado`, `inject` periódico, dashboard 2.0, alerta no Telegram, abas numeradas e um simulador por inject.

## Quem faz o quê

| Peça | Responsabilidade | Mudou? |
|---|---|---|
| ESP32 + ePaper | Lê beacons, publica `scan` e `status`, mostra `aviso` | só 2 linhas novas no firmware (abaixo) |
| Site Flask | Recepção, cadastro, `scan` → setor (grava `posicoes`) e publica `setor` | **não muda** |
| Node-RED | Tudo que é *reação*: avisos, alertas, painel, Telegram | novo / evoluído |
| PostgreSQL (`museu`) | Fonte da verdade | 1 tabela nova: `avisos` |

O cálculo "qual é o setor" continua no site (`banco.registrar_scan`). O Node-RED **não** escuta `scan`: ele reage ao `setor` que o site publica, para não haver dois lugares gravando `posicoes`.

```mermaid
flowchart LR
  ESP["ESP32 + ePaper<br/>NAV-01 … NAV-N"]
  BRK(("Broker MQTT<br/>mqtt.janks.dev.br:8883"))
  SITE["Site Flask<br/>recepção · painel · scan→setor"]
  NR["Node-RED<br/>abas 1 a 5"]
  PG[("PostgreSQL<br/>schema museu")]
  TG["Telegram<br/>equipe"]
  DASH["Dashboard 2.0<br/>/museu/painel"]

  ESP -- "status · scan · desconectado* · ajuda*" --> BRK
  BRK -- "visitante · fim · aviso" --> ESP
  BRK -- "status · scan" --> SITE
  SITE -- "visitante · fim · setor" --> BRK
  SITE <--> PG
  BRK -- "setor · status · desconectado* · ajuda*" --> NR
  NR -- "aviso" --> BRK
  NR <--> PG
  NR <--> TG
  NR --> DASH
```
`*` = tópico novo.

## Tópicos MQTT

Prefixo `museu/{id}/…`, `{id}` = `NAV-01`, `NAV-02`…

| Tópico | Quem publica → quem assina | Conteúdo | Situação |
|---|---|---|---|
| `visitante` | site → ESP (retida) | `{"nome","idioma","grupo"}` | existe |
| `fim` | site → ESP | `{"motivo":"devolvido"}` | existe |
| `status` | ESP → site **e Node-RED** | `{"bateria":87}` | existe (Node-RED só lê) |
| `scan` | ESP → site | `{"beacons":[{"id","rssi"}]}` | existe |
| `setor` | site → **Node-RED** (retida) | `{"setor_id":2,"setor":"Galeria…"}` | existe |
| `aviso` | **Node-RED → ESP** (QoS 1, não retida) | `{"tipo","texto"}` | existe, agora com texto no idioma do visitante |
| `desconectado` | broker (Last Will do ESP) → Node-RED | `"NAV-01"`, **não retida** | **novo** |
| `ajuda` | ESP → Node-RED | `{"setor_id":2}` (opcional) | **novo** |

`aviso.tipo`: `evento` · `amigo` · `encerra` · `bateria` · `ajuda` · `geral`.

## Pipelines (de onde até onde)

Arquivos em `nodered/`. **Núcleo** só precisa de `node-red-contrib-postgresql`.

| Aba | Arquivo | Entrada | Caminho | Saída |
|---|---|---|---|---|
| 1 Avisos | núcleo | `museu/+/setor` | `function` → `postgresql` (eventos do setor / amigos do grupo) → `function` (texto pt/en/es) → `change` (payload→queryParameters) → `postgresql` INSERT … ON CONFLICT → `function` (só se for novo) | `museu/{id}/aviso` |
| 1 Avisos | núcleo | `inject` 60 s | `postgresql` (evento termina em ≤ 30 min, visitante em outro setor) → mesmo tail | `museu/{id}/aviso` |
| 2 Monitor | núcleo | `museu/+/status` | `function` (< 30 %, rearma em 40 %) → `postgresql` (quem está com ele) → `function` | Telegram (equipe) + `aviso` `bateria` |
| 2 Monitor | núcleo | `museu/+/desconectado` | `function` (anti-oscilação 2 min) → `postgresql` → `function` | Telegram (equipe) |
| 2 Monitor | núcleo | `museu/+/ajuda` | idem, anti-repetição 30 s | Telegram + `aviso` `ajuda` |
| 2 Monitor | núcleo | `inject` 60 s | `postgresql` (emprestados sem contato > 3 min) → `function` (1 aviso por queda) | Telegram (equipe) |
| 3 Dashboard | dashboard | `inject` 10 s | 6 × `postgresql` → `ui-text` / `ui-chart` barras / `ui-table` | `/museu/painel` |
| 3 Dashboard | dashboard | `museu/+/status` | `change` (série = id, valor = bateria) → `ui-chart` linha | `/museu/painel` |
| 4 Telegram | telegram | `telegram receiver` | `function` (`/status`, `/onde`, `/aviso`; só o `CHAT_ID`) → `postgresql` → `function` | Telegram; `/aviso` → aba 1 → `aviso` `geral` |
| 5 Simulador | núcleo | botões `inject` | `mqtt out` com os JSONs do `exemplos.sql` | tópicos acima |

As abas se falam por `link out` / `link in`: Monitor e Telegram entregam avisos ao tail da aba 1, e o Monitor entrega alertas de texto à aba 4. Sem a aba 4 importada, os alertas continuam aparecendo no `debug` "Alerta para a equipe".

### Por que o aviso agora é gravado no banco

O fluxo antigo guardava "já enviei" na memória do Node-RED (`flow.get("avisosEnviados")`). Ao reiniciar, a memória se perdia e as mensagens retidas de `setor` voltavam, repetindo avisos. Agora o tail faz

```sql
INSERT INTO museu.avisos (sessao_id, dispositivo_id, tipo, chave, texto)
SELECT s.id, s.dispositivo_id, $tipo, $chave, $texto
FROM museu.sessoes s WHERE s.dispositivo_id = $dispositivo AND s.fim IS NULL
ON CONFLICT (sessao_id, chave) DO NOTHING RETURNING …;
```

e só publica se voltou linha. Efeitos: sobrevive a reinício; não manda aviso a navegador devolvido (sem sessão ativa não insere); a chave vale por visita, então não precisa mais ouvir `museu/+/fim`; e a tabela serve de base para o painel.

## Como importar (ordem)

1. Rode `nodered/avisos.sql` no Beekeeper (depois do `schema.sql`; pode repetir).
2. Node-RED → Menu → Importar → `flows_museu_nucleo.json`. Abra o nó **MQTT Aula (museu B4)** → aba Security → usuário/senha da aula. Abra **PostgreSQL museu** → Security → usuário/senha. Deploy.
3. Opcional, painel: instale `@flowfuse/node-red-dashboard`, importe `flows_museu_dashboard.json`, Deploy, abra `http://localhost:1880/museu/painel`.
4. Opcional, Telegram: instale `node-red-contrib-telegrambot`, importe `flows_museu_telegram.json`, coloque o token no nó **bot**, duplo clique na aba → variáveis de ambiente → `CHAT_ID`.

Nenhum arquivo traz senha. O client ID do broker fica vazio (o Node-RED gera um), para não derrubar a conexão do site (`b4-site-museu`).

## Teste sem o ESP (aba 5)

Dados do `exemplos.sql`: Ana = NAV-02, Bruno = NAV-01, Tom = NAV-03, Ana e Bruno do mesmo grupo.

1. **Cria evento TESTE**: evento na Galeria que começou há 5 min.
2. **Site: Ana na Galeria** → `aviso` `evento` no NAV-02.
3. **Site: Bruno na Galeria** → `aviso` `amigo` nos dois.
4. Espere 1 min → Tom e Bruno recebem `encerra`.
5. **NAV-03 bateria 12%** → alerta; clicar de novo não repete.
6. **NAV-02 desconecta** / **pede ajuda** → alertas.

Para repetir: **Apaga avisos de hoje** e **Remove eventos TESTE**.

## O que falta fora do Node-RED

**Firmware (ESP32)**, no padrão da cola:
- `mqtt.setWill("museu/NAV-01/desconectado", "NAV-01");` **antes** de conectar (`setWill` depois do connect não vale). Não use retida.
- Publicar `museu/{id}/status` a cada ~60 s (com `millis()`), não só quando a bateria muda. É o que sustenta o alerta de "sem contato".
- Assinar `museu/{id}/aviso` e exibir `texto` (o contrato já existia).
- Opcional: no botão do meio (pino 5), `mqtt.publish("museu/NAV-01/ajuda", "{\"setor_id\":2}")`.

**Site Flask**, melhoria opcional (`app.py`, `receber_navegador`): apagar também a retida `museu/{id}/setor` ao devolver, com `mqtt_navegador.publicar(f"museu/{dispositivo}/setor", None, retida=True)`. O Node-RED já ignora payload vazio e agora também não envia nada sem sessão ativa, então isso é só limpeza.

## O que mudou em relação ao `fluxo-navegador-museu.json`

O fluxo antigo está em `~/Downloads/fluxo-navegador-museu.json`; o README cita `nodered/fluxo-navegador-museu.json`, mas esse arquivo não está na pasta do projeto. Problemas encontrados nele:

- A aba e o primeiro comentário usam o mesmo id (`b4museu000000001`).
- O ramo "Exposições fechando" consulta `museu.exposicoes`, que não existe mais no `schema.sql`: o nó dá erro a cada mudança de setor. Foi removido.
- Usuário/senha do MQTT e do PostgreSQL estão em texto puro no JSON. Não suba esse arquivo para o GitHub.
- `mqtt in` em modo `json` gera erro quando a retida é apagada (payload vazio). Agora é `auto-detect`, como na cola.
- Os avisos saíam só em português; agora seguem `visitantes.idioma` (pt, en, es).

## O que foi verificado

- Os 3 arquivos juntos: 114 nós, ids únicos, todas as ligações e links resolvem, o código de cada `function` compila, nenhuma credencial.
- As 18 queries rodaram no banco da aula em transação com `ROLLBACK`, pelo mesmo caminho do nó (`$nome` → parâmetros do servidor).
- 33 cenários (54 verificações) rodaram no Node-RED 5.0.9 com as bordas trocadas por stubs (mqtt, PostgreSQL, widgets, Telegram): textos nos 3 idiomas, histerese, anti-repetição, comandos, autorização do chat e os links entre abas.
- O núcleo foi carregado inteiro (sem stubs) com `node-red-contrib-postgresql`: sobe sem tipo faltando.

**Não verificado:** o aspecto dos widgets do Dashboard 2.0 (gráficos de barra e `ui-text` usam o formato das aulas, sem conferir no pacote); os nós `telegram receiver/sender` num Node-RED com o pacote; o broker MQTT real da aula; o firmware. Se um gráfico de barras vier vazio, abra o nó e confira Series / X key / Y key como na Prática 04.
