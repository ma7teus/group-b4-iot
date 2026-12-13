# Navegador do Museu · site de registro

Site em Python (Flask) que grava no PostgreSQL da aula e conversa com os navegadores (ESP32 + ePaper) pelo MQTT da aula.

## Páginas

| Rota | O que faz |
|---|---|
| `/` | Painel: setor atual de cada visitante e bateria de cada navegador |
| `/recepcao` | Entrega o navegador ao visitante e recebe de volta |
| `/navegadores` | Cadastro dos aparelhos, manutenção |
| `/eventos` | Eventos com horário (geram “está a 300 metros” e “encerra em 30 minutos”) |
| `/setores` | Setores do museu (posição na planta e raio) e os beacons de cada um |
| `/obras` | Obras de cada setor, com as curiosidades, e a última escolha feita no ESP |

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

Segue o plano do Mateus em [`docs/requisitos-tecnicos.md`](../docs/requisitos-tecnicos.md), seção 1. Com `MQTT_USUARIO` preenchido no `config.py`, o site publica o estado do museu em mensagens **retidas**: o broker entrega a última a quem assinar, mesmo que o ESP ligue depois. O site publica tudo ao conectar no broker e republica o tópico que mudou a cada cadastro ou remoção.

| Tópico | Direção | Conteúdo | Republicado quando |
|---|---|---|---|
| `museu/setores` | site → ESP (retida) | `{"setores": [{"id": 2, "nome": "Arte Moderna", "lat": -22.98, "lng": -43.23, "raio": 30}]}` | setor criado ou removido |
| `museu/setores/{id}/obras` | site → ESP (retida) | `{"obras": [{"id": 1, "nome": "Abaporu", "lat": -22.980046, "lng": -43.232713, "curiosidades": ["Pintado por Tarsila..."]}]}` | obra criada ou removida no setor |
| `museu/dispositivos` | site → ESP (retida) | `{"dispositivos": [{"mac": "24:6F:28:A1:00:01", "id": "NAV-01", "nome": "Ana Souza", "grupo": "Família Souza"}]}` | navegador cadastrado ou removido, empréstimo começa ou termina |
| `museu/{id}/status` | ESP → site | `{"bateria": 87}` | |
| `museu/{id}/scan` | ESP → site | `{"beacons": [{"id": "fda50693-a4e2-4fb1-afcf-c6eb07647825", "rssi": -61}]}` | |
| `museu/{id}/posicao` | ESP → site | `{"setor": 3}`: atração onde o navegador está, calculada por ele a cada 2 min (0 = fora de todas). O site grava em `museu.posicoes` e atualiza o último contato | |

- `lat`/`lng` saem da posição na planta (`x_pct`, `y_pct`) convertida pelos cantos de `museu.planta`; ficam `null` enquanto o setor não tem posição. Obra sem posição própria usa a do setor.
- “Obras perto de mim” fica todo no ESP: ele pega a própria posição pelo WiFi, assina as obras dos setores dentro do raio e ordena pela distância. A geolocalização erra uns 13 m, então a lista separa salas e alas, não obras vizinhas.
- Em `museu/dispositivos`, navegador sem empréstimo vai com `nome` e `grupo` vazios.
- Nomes de setor, obra e visitante têm no máximo 12 letras (o ePaper não quebra linha).
- Removendo um setor, o site apaga a retida de `museu/setores/{id}/obras` (mensagem vazia, retida).
- No `scan`, `id` é o UUID do beacon BLE (o `getProximityUUID().toString()` da Prática 3) ou o BSSID do roteador WiFi. O setor do visitante é o do beacon cadastrado com o RSSI mais forte.

Para ver o que o ESP recebe: no MQTTX, assine `museu/#`. Para testar sem o ESP, publique as mensagens `status` e `scan` pelo MQTTX.

## Alertas na tela do ESP (`tela/4`)

Ao cadastrar um evento em `/eventos`, o site publica o alerta no MQTT e o ESP mostra na tela.

| Tópico | Direção | Conteúdo |
|---|---|---|
| `tela/4` | site → ESP | `{"tela": 1, "nome": "Visita guiad", "distancia": 300}` (ao cadastrar um evento) |
| `tela/4` | → ESP | `{"tela": 2, "nome": "Museu", "minutos": 30}` mostra “Museu encerra em 30 minutos, visite enquanto há tempo!” (botão “Alerta de fechamento” em `/eventos`, com os minutos editáveis de 1 a 120; não grava no banco) |
| `escolha/4` | ESP → site | `{"indice": 0, "obra": "Abaporu", "lista": "todas"}` (clique longo numa obra); o site mostra a última escolha em `/obras` |

- O ESP é o `tests/telas_wepaper_mqtt.cpp` do GitHub: assina `tela/4` e desenha "Visita guiad está a 300 metros de você."
- `nome` é o título cortado em 12 letras (o ePaper não quebra linha) e `distancia` é fixa em 300 (ainda não há distância real até o evento).
- Precisa de `MQTT_USUARIO` e `MQTT_SENHA` no `config.py`. Sem eles o site só imprime `(sem MQTT) tela/4 …` no terminal.
- A mensagem não é retida: ligue o ESP antes de cadastrar. Para testar só o ESP, publique o mesmo JSON em `tela/4` pelo MQTTX.

## Grafana

Dois dashboards em `grafana/` (Operação ao vivo e Análise da visitação), com o script de posições fictícias para testar. Como importar e o que cada painel mostra: [`grafana/README.md`](grafana/README.md).
