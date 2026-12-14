# Navegador do Museu · site de registro

Site em Python (Flask) que grava no PostgreSQL da aula e conversa com os navegadores (ESP32 + ePaper) pelo MQTT da aula.

## Páginas

| Rota | O que faz |
|---|---|
| `/` | Painel: atração atual de cada visitante e bateria de cada navegador |
| `/recepcao` | Entrega o navegador ao visitante e recebe de volta |
| `/navegadores` | Cadastro dos aparelhos, manutenção |
| `/eventos` | Eventos com horário (geram “está a 300 metros” e “encerra em 30 minutos”) |
| `/atracoes` | Atrações de `public.atracoes` (posição na planta, raio, quantas obras); adiciona novas |
| `/obras` | Obras de `public.obra` por atração; adiciona novas |

`public.atracoes` e `public.obra` são as tabelas da turma: o site só lê e adiciona linhas, não remove nem muda a estrutura.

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
2. `exemplos.sql` é opcional: **apaga tudo do schema `museu`** e coloca dados de exemplo. Não mexe em `public.atracoes` nem em `public.obra`.
3. Banco criado antes de 14/12/2026: rode uma vez o `migracao_atracoes.sql` (no `projeto_b` já foi rodado).

Atrações e obras vêm das tabelas da turma (`public.atracoes`, `public.obra`). Em `museu.posicoes` e `museu.eventos`, `atracao_id` é o id de `public.atracoes`, sem chave estrangeira (a tabela da turma não muda); o site confere o id antes de gravar.

## MQTT

Segue o plano do Mateus em [`docs/requisitos-tecnicos.md`](../docs/requisitos-tecnicos.md), seção 1. Com `MQTT_USUARIO` preenchido no `config.py`, o site publica o estado do museu em mensagens **retidas**: o broker entrega a última a quem assinar, mesmo que o ESP ligue depois. O site publica tudo ao conectar no broker e republica o tópico que mudou a cada cadastro ou remoção.

| Tópico | Direção | Conteúdo | Republicado quando |
|---|---|---|---|
| `museu/setores` | site → ESP (retida) | Atrações de `public.atracoes`: `{"setores": [{"id": 3, "nome": "Safari", "resumo": "...", "lat": -22.98, "lng": -43.23, "raio": 4}]}` | atração adicionada em `/atracoes` |
| `museu/setores/{id}/obras` | site → ESP (retida) | Obras de `public.obra` da atração `{id}`: `{"obras": [{"id": 27, "nome": "Leão", "artista": "", "ano": "", "descricao": "...", "lat": -22.98, "lng": -43.23, "curiosidades": ["..."]}]}` | obra adicionada em `/obras` |
| `museu/dispositivos` | site → ESP (retida) | `{"dispositivos": [{"mac": "24:6F:28:A1:00:01", "id": "NAV-01", "nome": "Ana Souza", "grupo": "Família Souza"}]}` | navegador cadastrado ou removido, empréstimo começa ou termina |
| `museu/{id}/posicao` | ESP → site | `{"setor": 3}`: id da atração onde o navegador está, calculada por ele a cada 2 min (0 = fora de todas). O site grava em `museu.posicoes` e atualiza o último contato | |
| `museu/{id}/status` | ESP → site | `{"bateria": 87}` (o firmware ainda não envia) | |

- O tópico e o campo continuam com o nome "setores"/"setor" para não mudar o firmware: no ESP, cada atração é um setor.
- `lat`/`lng` saem da posição na planta (`coordenada_x`, `coordenada_y`, em %) convertida pelos cantos de `museu.planta`; ficam `null` enquanto a atração não tem posição. Obra sem posição própria usa a da atração.
- Obra e atração se ligam pelo nome (`public.obra.atracao` = `public.atracoes.nome`): obra com atração que não existe não chega ao ESP (aparece em laranja em `/obras`).
- Em `museu/dispositivos`, navegador sem empréstimo vai com `nome` e `grupo` vazios.
- Textos longos (resumo, descrição, curiosidade) são cortados em 200 caracteres para caber no ePaper e no buffer do ESP.

Para ver o que o ESP recebe: no MQTTX, assine `museu/#`. Para testar sem o ESP, publique `museu/NAV-01/posicao` com `{"setor": 3}` pelo MQTTX.

## Alertas na tela do ESP (`tela/4`)

Ao cadastrar um evento em `/eventos`, o site publica o alerta no MQTT e o ESP mostra na tela.

| Tópico | Direção | Conteúdo |
|---|---|---|
| `tela/4` | site → ESP | `{"tela": 1, "nome": "Visita guiad", "distancia": 300}` (ao cadastrar um evento) |
| `tela/4` | → ESP | `{"tela": 2, "nome": "Museu", "minutos": 30}` mostra “Museu encerra em 30 minutos, visite enquanto há tempo!” (botão “Alerta de fechamento” em `/eventos`, com os minutos editáveis de 1 a 120; não grava no banco) |

- O navegador (`src/`) assina `tela/4` e mostra o alerta por cima de qualquer tela.
- `nome` é o título cortado em 12 letras (o ePaper não quebra linha) e `distancia` é fixa em 300 (ainda não há distância real até o evento).
- Precisa de `MQTT_USUARIO` e `MQTT_SENHA` no `config.py`. Sem eles o site só imprime `(sem MQTT) tela/4 …` no terminal.
- A mensagem não é retida: ligue o ESP antes de cadastrar. Para testar só o ESP, publique o mesmo JSON em `tela/4` pelo MQTTX.

## Grafana

Dois dashboards em `grafana/` (Operação ao vivo e Análise da visitação), com o script de posições fictícias para testar. Como importar e o que cada painel mostra: [`grafana/README.md`](grafana/README.md).
