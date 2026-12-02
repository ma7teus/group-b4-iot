# group-b4-iot

Navegador do Museu · grupo B4: um ESP32 com ePaper que acompanha o visitante pelo museu, mais o site de recepção e os fluxos do Node-RED.

| Pasta | O que tem |
|---|---|
| `tests/` | Testes do firmware do ESP32: telas do ePaper via MQTT, totem e cliente BLE, geolocalização pelo WiFi |
| `site/` | Site Flask de recepção e cadastros, com PostgreSQL e MQTT ([README](site/README.md)) |
| `site/grafana/` | Dashboards do Grafana: operação ao vivo e análise de visitação ([README](site/grafana/README.md)) |
| `site/nodered/` | Fluxos do Node-RED: avisos, monitor, dashboard e Telegram ([desenho](site/nodered/DESENHO.md)) |

As senhas ficam fora do repositório: o site lê de `site/config.py` (copie de `site/config_exemplo.py`) e os fluxos do Node-RED são importados sem credenciais.
