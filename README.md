# Navegador do Museu · grupo B4

Projeto da disciplina ENG4051. Um navegador de bolso (ESP32-S3 com tela ePaper e joystick) acompanha o visitante pelo museu: mostra as atrações e as obras, as que estão perto dele, e avisa quando um evento vai começar, quando o museu vai fechar ou quando alguém do mesmo grupo está por perto. A recepção empresta os navegadores por um site, que também publica os dados do museu e recebe a posição de cada navegador para os dashboards do Grafana.

## Integrantes

| Nome |
|---|
| Aviv Cozer |
| Frederico Machado |
| Luis Felipe Gadelha |
| Mateus Barreto |

## Visão geral

```
┌──────────────── NAVEGADOR (ESP32-S3) ────────────────┐       ESP-NOW (beacon ~6x/s)
│ ePaper 2.9" + joystick + bússola GY-271              │◄────────────────────────► outros navegadores
│ posição pelo WiFi + Google Geolocation (a cada 2 min)│       ("dispositivo perto")
└───────────────────────┬──────────────────────────────┘
                        │ MQTT com TLS (mqtt.janks.dev.br:8883)
                        │  ← atrações, obras, navegadores (mensagens retidas), alertas
                        │  → posição do navegador (museu/{id}/posicao)
┌───────────────────────┴──────────────────────────────┐
│ SITE (Flask): recepção, cadastros, eventos, alertas  │
└───────────────────────┬──────────────────────────────┘
                        │ SQL
┌───────────────────────┴──────────────┐      ┌─────────────────────────────┐
│ PostgreSQL: public.atracoes,         │◄─────│ Grafana: operação ao vivo e │
│ public.obra e o schema museu         │      │ análise de visitação        │
└──────────────────────────────────────┘      └─────────────────────────────┘
```

## Pastas

| Pasta | O que tem |
|---|---|
| [`src/`](src/) | Firmware do navegador (Arduino, ESP32-S3) |
| [`site/`](site/) | Site Flask de recepção e cadastros, com PostgreSQL e MQTT ([README](site/README.md)) |
| [`site/grafana/`](site/grafana/) | Dashboards do Grafana ([README](site/grafana/README.md)) |
| [`hardware/pcb/`](hardware/pcb/) | Projeto da PCB no EasyEDA |
| [`hardware/caixa/`](hardware/caixa/) | Caixa impressa em 3D: STL da base e da tampa, e STEP para editar |
| [`docs/`](docs/) | Desenho do MVP: [experiência do usuário](docs/ux.md) e [requisitos técnicos](docs/requisitos-tecnicos.md) |
| [`tests/`](tests/) | Testes feitos durante o projeto: telas do ePaper via MQTT, totem e cliente BLE, geolocalização e aviso por localização |

## Hardware

| Componente | Modelo | Função |
|---|---|---|
| Microcontrolador | ESP32-S3 (16 MB de flash, 8 MB de PSRAM) | WiFi, MQTT, ESP-NOW |
| Tela | ePaper 2.9" (GxEPD2_290_T94_V2), 296×128 em paisagem | Telas de navegação e alertas |
| Joystick | 5 direções | Cima/baixo escolhem, meio entra, esquerda volta |
| Bússola | GY-271 (QMC5883L, QMC5883P ou HMC5883L) | Seta apontando para a atração |

- **Caixa (Onshape):** [projeto 3D da caixa](https://cad.onshape.com/documents/b345e9836c0a5009fa4175de/w/5dd99f8f5915b0378efcd82f/e/9d49b2db17cb156f6c854bc5). Cópia exportada em [`hardware/caixa/`](hardware/caixa/): `Base.stl` e `Tampa.stl` (em milímetros, para imprimir) e `Caixa.step` (as duas peças, para abrir em outro CAD).
- **PCB (EasyEDA):** [`hardware/pcb/PCB_PCB_Proj-Final_2026-12-10.json`](hardware/pcb/PCB_PCB_Proj-Final_2026-12-10.json). Para abrir, no EasyEDA Standard: *File → Open → EasyEDA Source*.

### Pinagem

A constante `PLACA_PROTOBOARD` em [`src/dados.h`](src/dados.h) escolhe a pinagem: `true` para a protoboard com fios, `false` para a PCB.

| Sinal | Protoboard | PCB |
|---|---|---|
| Tela CS / DC / RST / BUSY | 10 / 14 / 15 / 16 | 8 / 13 / 9 / 10 |
| Tela SCK / MOSI | 12 / 11 | 12 / 11 |
| Joystick cima / baixo / esquerda / meio | 1 / 2 / 3 / 5 | 16 / 5 / 15 / 6 |
| Joystick comum (COM) | GND | GPIO 17 em nível baixo (joystick deitado, ver [`botoes.h`](src/botoes.h)) |
| Bússola SDA / SCL | 8 / 9 | 41 / 42 |

## Como o navegador funciona

1. **Recepção:** o atendente entrega o navegador no site (nome, idioma e grupo do visitante). O site republica a lista de navegadores, e o ESP se reconhece pelo MAC.
2. **Menu:** "Todos os setores" (lista) ou "Setores próximos" (mini mapa com as atrações dentro do raio e o navegador no meio).
3. **Atração → obras → obra:** o resumo da atração, a lista de obras e, em cada obra, artista, ano, descrição e curiosidades, uma por página.
4. **Alertas por cima de qualquer tela:** evento perto, museu encerrando (enviados pelo site em `tela/4`) e dispositivo do mesmo grupo perto (ESP-NOW). Qualquer botão fecha.
5. **Posição:** a cada 2 minutos o navegador descobre onde está (scan do WiFi + Google, sem travar a tela) e publica a atração onde está. O site grava em `museu.posicoes`, que alimenta o painel e o Grafana.
6. **Devolução:** o atendente recebe o navegador de volta no site, e o nome do visitante sai do navegador.

Detalhes das telas e das regras em [`docs/ux.md`](docs/ux.md).

## Firmware ([`src/`](src/))

Os módulos são juntados por `main.cpp` com `#include`, nesta ordem; cada um só usa o que veio antes dele.

| Arquivo | O que faz |
|---|---|
| `segredos.h` | Senhas do WiFi e do MQTT e a chave do Google (fora do git; copiar de `segredos.exemplo.h`) |
| `certificados.h` | Certificado público da autoridade do broker (ISRG Root X1) |
| `dados.h` | Estado compartilhado: atrações, obras, tela atual, alerta aberto, `PLACA_PROTOBOARD` |
| `localizacao.h` | Posição pelo WiFi + Google a cada 2 min, distância (Haversine) e atrações próximas |
| `conexao_mqtt.h` | Conexão com o broker, leitura do JSON do site e publicação da posição |
| `espnow.h` | Beacon entre navegadores e o alerta "dispositivo perto" |
| `bussola.h` | GY-271: rumo do navegador e seta para a atração |
| `telas.h` | Tudo que é desenhado no ePaper (menu, mini mapa, obra, alertas) |
| `botoes.h` | O que cada direção do joystick faz em cada tela |
| `main.cpp` | `setup()` e `loop()` |

## Tópicos MQTT

| Tópico | Direção | Conteúdo |
|---|---|---|
| `museu/setores` | site → ESP (retida) | Atrações (`public.atracoes`): id, nome, lat/lng, raio |
| `museu/setores/{id}/obras` | site → ESP (retida) | Obras da atração (`public.obra`): título, artista, ano, curiosidades, lat/lng |
| `museu/dispositivos` | site → ESP (retida) | Navegadores: MAC, id, visitante e grupo |
| `tela/4` | site → ESP | Alerta: evento perto ou museu encerrando |
| `museu/{id}/posicao` | ESP → site | `{"setor": 3}`: atração onde o navegador está (0 = fora de todas) |
| `museu/posicao-teste` | teste → ESP | Posição simulada, para testar parado |

A conexão usa TLS na porta 8883. Formatos completos no [README do site](site/README.md#mqtt).

## Como compilar e gravar o firmware

1. Instale o **Arduino IDE 2** e, no gerenciador de placas, o **esp32 da Espressif, versão 3.x** (testado na 3.3.3; o ESP-NOW usa a API da 3.x).
2. No gerenciador de bibliotecas, instale:

   | Biblioteca | Versão testada |
   |---|---|
   | GxEPD2 (Jean-Marc Zingg) | 1.6.9 |
   | U8g2_for_Adafruit_GFX | 1.8.0 |
   | Adafruit GFX Library (e Adafruit BusIO) | 1.12.6 |
   | ArduinoJson | 7.4.3 |
   | MQTT (Joël Gähwiler, 256dpi) | 2.5.3 |
   | GFButton | 1.0.0 |

3. Copie `src/segredos.exemplo.h` para `src/segredos.h` e preencha o WiFi, o usuário e a senha do MQTT e a chave da Google Geolocation API.
4. Ajuste `PLACA_PROTOBOARD` em `src/dados.h` para a placa que vai gravar.
5. Abra `src/src.ino` no Arduino IDE e escolha:
   - Placa: **ESP32S3 Dev Module**
   - USB CDC On Boot: **Enabled**
   - Flash Size: **16MB**
   - Partition Scheme: **16M Flash (3MB APP/9.9MB FATFS)**
6. Ligue o ESP32-S3 pelo conector USB **nativo** (o marcado "USB", não o "COM") e clique em *Upload*. O log sai no Serial Monitor a 115200.

> Se a tela der `Busy Timeout!` no log, quase sempre é alimentação: troque o cabo ou a porta USB do computador.

## Como rodar o site

Ver o [README do site](site/README.md#como-rodar): Python com as dependências de `site/requirements.txt`, e `site/config.py` copiado de `site/config_exemplo.py` com o banco e o MQTT preenchidos.
