# group-b4-iot

Navegador do Museu · grupo B4: um ESP32 com ePaper que acompanha o visitante pelo museu, mais o site de recepção e os fluxos do Node-RED.

| Pasta | O que tem |
|---|---|
| `docs/` | Desenho do MVP: experiência do usuário e requisitos técnicos |
| `tests/` | Testes do firmware do ESP32: telas do ePaper via MQTT, totem e cliente BLE, geolocalização pelo WiFi, aviso por localização e ESP-NOW |
| `site/` | Site Flask de recepção e cadastros, com PostgreSQL e MQTT ([README](site/README.md)) |
| `site/grafana/` | Dashboards do Grafana: operação ao vivo e análise de visitação ([README](site/grafana/README.md)) |

As senhas ficam fora do repositório: o site lê de `site/config.py` (copie de `site/config_exemplo.py`) e os fluxos do Node-RED são importados sem credenciais.
