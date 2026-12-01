# Requisitos técnicos — Navegador do Museu (rascunho para avaliação)

Decisões técnicas que sustentam o fluxo descrito em [ux.md](ux.md). Tudo aqui é
proposta: marcar como decidido depois de o grupo avaliar.

## 1. Dados do museu via MQTT (mensagens retidas)

Setores, obras e curiosidades são **estado** do museu, não eventos. Por isso o site
publica tudo com **retain**: o broker guarda a última mensagem de cada tópico e a
entrega na hora a quem assinar, mesmo que o ESP ligue depois da publicação. Quando
algo muda, o site republica no mesmo tópico (também retida) e quem está inscrito
recebe na hora, pelo mesmo `subscribe`. Não precisa de tópico separado de "mudou".

No site do Fred: `publicar(topico, dados, retida=True)` (a função já aceita).

### Tópicos

| Tópico | Direção | Conteúdo | O ESP assina quando |
|---|---|---|---|
| `museu/setores` | site → ESP | Lista leve de setores, sem obras | Sempre, ao conectar |
| `museu/setores/{id}/obras` | site → ESP | Obras daquele setor, com curiosidades | Ao entrar no setor; cancela ao sair |
| `museu/dispositivos` | site → ESP | Navegadores cadastrados e o visitante de cada um | Sempre, ao conectar |

Dividir em dois níveis mantém cada mensagem pequena e faz o ESP guardar na memória
só as obras do setor aberto. Assinar ao entrar no setor funciona como uma consulta:
o retain entrega as obras na hora.

### Formatos

`museu/setores`
```json
{"setores": [
  {"id": 2, "nome": "Arte Moderna", "lat": -22.98, "lng": -43.23, "raio": 30}
]}
```
- `lat`/`lng`/`raio` alimentam o filtro de setores por geolocalização.

`museu/setores/2/obras`
```json
{"obras": [
  {"id": 7, "nome": "GabiDeusa", "curiosidades": ["Pintada em 1931...", "Foi restaurada em..."]}
]}
```

`museu/dispositivos`
```json
{"dispositivos": [
  {"mac": "24:6F:28:A1:00:01", "id": "NAV-01", "nome": "Fulano", "grupo": "Família Silva"}
]}
```
- Montado a partir de `dispositivos` + `sessoes` (empréstimo ativo) + `visitantes`.
- Navegador sem empréstimo ativo: `nome` e `grupo` vazios (não gera nem recebe alerta).
- Republicado (retido) sempre que um empréstimo começa ou termina.

- Nomes com no máximo 12 caracteres (o ePaper não quebra linha).
- Tamanho de cada curiosidade: a definir com o Luis (a tela comporta ~4 linhas de ~28 letras).

### Requisitos no ESP

- Três variáveis globais: a lista de setores, as obras do setor aberto e a lista de
  dispositivos. Cada mensagem recebida substitui a variável inteira (e pede redesenho,
  quando afeta a tela).
- Aumentar o buffer do cliente MQTT: hoje `MQTTClient mqtt(1000)` corta mensagens
  acima de 1000 bytes; usar ~4096.
- Lista nova com o visitante navegando: aplicar só se o botão ficou parado ~20 s;
  se o setor ou a obra aberta sumir, voltar para Setores.

### Para testar antes do banco ficar pronto

- Publicar os JSONs à mão, retidos, pelo MQTTX.
- Para "apagar" uma mensagem retida: publicar mensagem vazia, retida, no mesmo tópico.

## 2. Proximidade entre navegadores (ESP-NOW)

Base: código do Aviv em `tests/test_aviso_localizacao_epaper.cpp`.

### Beacon
- Cada navegador envia por **broadcast** ESP-NOW (`FF:FF:FF:FF:FF:FF`) ~6 vezes por
  segundo, com variação aleatória de 0–50 ms no intervalo para as placas não colidirem.
- A identidade vem do **MAC de origem**, que o ESP-NOW entrega em toda mensagem
  recebida. O conteúdo do beacon não precisa levar nome; o nome vem de `museu/dispositivos`.
- Cada ESP descobre quem é procurando o próprio MAC em `museu/dispositivos`
  (substitui o `MEU_NOME` fixo no código).

### Detecção
- Tabela de vizinhos por MAC, com RSSI suavizado por média móvel (70% anterior, 30% novo).
- Histerese: entra em "perto" acima de -50 dBm; sai abaixo de -60 dBm.
- Sem ouvir um vizinho por 4 s: considera que ele se afastou. Por 30 s: remove da tabela.
- RSSI → distância com a fórmula da Teoria03 (referência de -59 dBm a 1 m).
- Todos esses valores são iniciais: **calibrar com as placas** antes de fechar.

### Filtro e integração com os alertas
- Só gera alerta se o vizinho estiver em `museu/dispositivos` **e** for do mesmo `grupo`
  que este navegador (com grupo não vazio).
- A detecção não desenha a tela: ela só **pede** o alerta "foguete próximo" à camada de
  alertas, que cuida de fila, cooldown, expiração e de restaurar a tela (ver [ux.md](ux.md)).
- A distância é lida uma vez, quando o alerta abre; não redesenha a cada mudança de RSSI.

### Restrições
- Todos os navegadores precisam estar no **canal do mesmo roteador WiFi**: o ESP-NOW
  usa o canal em que a placa está conectada.
- O scan WiFi da geolocalização troca de canal e deixa o ESP-NOW surdo por ~2–3 s.
  O timeout de 4 s cobre isso com pouca folga; evitar scans frequentes.
- Exige o core ESP32 3.x (assinatura do callback de recepção com `esp_now_recv_info_t`).

## Dependências

| Quem | O quê |
|---|---|
| Fred (site/banco) | Tabela de obras com curiosidades; `lat`/`lng`/`raio` em `setores`; publicar `museu/setores`, `museu/setores/{id}/obras` e `museu/dispositivos` com retain (ao iniciar o site e a cada mudança). |
| Luis (telas) | Subir as telas de Setores e de Obra (curiosidades); definir o tamanho máximo de uma curiosidade. |
| Aviv (ESP-NOW) | Trocar o desenho direto da tela 3 por um pedido de alerta; usar o MAC + `museu/dispositivos` no lugar do `MEU_NOME`; filtrar por grupo. |
