# Navegador do Museu · site de registro

Site em Python (Flask) que grava no PostgreSQL da aula e conversa com os navegadores (ESP32 + ePaper) pelo MQTT da aula.

## Páginas

| Rota | O que faz |
|---|---|
| `/` | Painel: setor atual de cada visitante e bateria de cada navegador |
| `/recepcao` | Entrega o navegador ao visitante e recebe de volta |
| `/navegadores` | Cadastro dos aparelhos, manutenção |
| `/eventos` | Eventos com horário (geram “está a 300 metros” e “encerra em 30 minutos”) |
| `/setores` | Setores do museu e os beacons de cada um |
| `/obras` | Obras e atrações reais do banco da aula (só leitura) e envio das obras para o ESP |

## Como rodar

```bash
python3 -m venv .venv
source .venv/bin/activate          # no Windows: .venv\Scripts\activate
pip install -r requirements.txt
cp config_exemplo.py config.py     # e preencha as senhas
python3 app.py                     # abre em http://localhost:8000
```

## Banco de dados

Tudo fica no schema `museu` do banco `projeto_b`, separado das tabelas das práticas.
Rode uma vez no Beekeeper Studio (ou `psql`):

1. `schema.sql` cria as tabelas (pode rodar de novo, não apaga nada).
2. `exemplos.sql` é opcional: **apaga tudo do schema `museu`** e coloca dados de exemplo.

## MQTT

Com `MQTT_USUARIO` preenchido no `config.py`, o site:

| Tópico | Direção | Conteúdo |
|---|---|---|
| `museu/{id}/visitante` | site → ESP (retida) | `{"nome": "Ana", "idioma": "pt", "grupo": "Família Souza"}` |
| `museu/{id}/fim` | site → ESP | `{"motivo": "devolvido"}` |
| `museu/{id}/status` | ESP → site | `{"bateria": 87}` |
| `museu/{id}/scan` | ESP → site | `{"beacons": [{"id": "fda50693-a4e2-4fb1-afcf-c6eb07647825", "rssi": -61}]}` |
| `museu/{id}/setor` | site → Node-RED (retida) | `{"setor_id": 2, "setor": "Galeria de Arte Moderna"}` (só quando o setor muda) |

No `scan`, `id` é o UUID do beacon BLE (o `getProximityUUID().toString()` da Prática 3) ou o BSSID do roteador WiFi. O setor do visitante é o do beacon cadastrado com o RSSI mais forte.

Para testar sem o ESP, publique essas mensagens pelo MQTTX.

## Teste simples: evento cadastrado → tela do ESP

Atalho que dispensa o Node-RED: ao cadastrar um evento em `/eventos`, o próprio site publica no MQTT e o ESP mostra na tela.

| Tópico | Direção | Conteúdo |
|---|---|---|
| `tela/4` | site → ESP | `{"tela": 1, "nome": "Visita guiad", "distancia": 300}` (ao cadastrar um evento) |
| `tela/4` | site → ESP | `{"tela": 4, "obras": ["GabiDeusa", "Placa de reclamação Ea-Nasir", "ObraLieng"]}` (botão em `/obras`) |
| `tela/4` | → ESP | `{"tela": 2, "nome": "Museu", "minutos": 30}` mostra “Museu encerra em 30 minutos, visite enquanto há tempo!” (botão “Alerta de fechamento” em `/eventos`, com os minutos editáveis de 1 a 120; não grava no banco) |
| `escolha/4` | ESP → site | `{"indice": 0, "obra": "GabiDeusa"}` (clique longo na tela 4); o site mostra a última escolha em `/obras` |

- O ESP é o do commit `8b12796` do GitHub (`tests/telas_wepaper_mqtt.cpp`): assina `tela/4` e desenha "Visita guiad está a 300 metros de você."
- `nome` é o título cortado em 12 letras (o ePaper não quebra linha) e `distancia` é fixa em 300 (ainda não há distância real até o evento).
- Precisa de `MQTT_USUARIO` e `MQTT_SENHA` no `config.py`. Sem eles o site só imprime `(sem MQTT) tela/4 …` no terminal.
- A mensagem não é retida: ligue o ESP antes de cadastrar. Para testar só o ESP, publique o mesmo JSON em `tela/4` pelo MQTTX.

## Node-RED

Os fluxos ficam em `nodered/`. O desenho dos pipelines e a ordem de importação estão em [`nodered/DESENHO.md`](nodered/DESENHO.md).

| Arquivo | O que faz | Pacote extra |
|---|---|---|
| `avisos.sql` | Tabela `museu.avisos` (rode depois do `schema.sql`) | — |
| `flows_museu_nucleo.json` | Avisos (`museu/+/setor` → `museu/{id}/aviso`), monitor de bateria, queda e ajuda, simulador | `node-red-contrib-postgresql` |
| `flows_museu_dashboard.json` | Painel em `/museu/painel` | `@flowfuse/node-red-dashboard` |
| `flows_museu_telegram.json` | Alertas e comandos da equipe no Telegram | `node-red-contrib-telegrambot` |

Nenhum arquivo traz senha: depois de importar, preencha usuário e senha nos nós de MQTT e PostgreSQL.

## Grafana

Dois dashboards em `grafana/` (Operação ao vivo e Análise da visitação), com o script de posições fictícias para testar. Como importar e o que cada painel mostra: [`grafana/README.md`](grafana/README.md).
