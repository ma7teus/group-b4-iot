# Experiência do usuário — Navegador do Museu

Como o visitante usa o navegador (ESP32 + ePaper + 1 botão). Serve de guia para a
implementação; não é especificação de código.

## Ideia central: duas camadas

| Camada | O que é | Quem controla |
|---|---|---|
| **Navegação** | Telas "passivas" com estado persistente: listas que o visitante percorre. | Só o visitante, pelo botão. |
| **Alertas** | Pop-ups que tomam a tela por cima de qualquer coisa. | O sistema (ESP-NOW, site). O visitante só fecha. |

A navegação nunca muda sozinha. Um alerta sempre guarda a tela que estava antes e,
ao ser fechado, devolve o visitante exatamente para onde ele estava (mesma lista,
mesmo item marcado).

## Botão

| Gesto | Na navegação | Em um alerta |
|---|---|---|
| Clique curto | Próximo item da lista | Fecha o alerta |
| Clique longo (> 1 s) | Entra / seleciona o item | Fecha o alerta |
| Clique duplo (< 0,4 s entre cliques) | Volta uma tela | Fecha o alerta |

Obs.: o clique curto só é confirmado ~0,4 s depois, para dar tempo de detectar o duplo.

## Telas de navegação

```
[Setores]  ──longo──►  [Obras do setor]  ──longo──►  [Obra]
    ▲                        │   ▲                      │
    └───────── duplo ────────┘   └──────── duplo ───────┘
```

1. **Setores** (tela inicial / default): lista de setores do museu, com marcador no item atual.
2. **Obras do setor**: lista de obras do setor escolhido. Clique longo entra na obra
   (e registra a escolha do visitante).
3. **Obra**: nome da obra e uma curiosidade por vez. Clique curto passa para a próxima
   curiosidade (volta à primeira depois da última); clique duplo volta para a lista de obras.

Setores, obras e curiosidades vêm do site: se o museu mudar algo, as listas se atualizam
sozinhas, respeitando a regra de não mexer na lista enquanto o visitante navega.
Se o setor ou a obra aberta deixar de existir, o visitante volta para **Setores**.

## Geolocalização: filtra, não desenha

- O WiFi (API do Google) estima a posição do visitante de tempos em tempos.
- A lista de **Setores** mostra só os setores dentro de um raio dessa posição
  (ordem sugerida: o mais perto primeiro).
- Se a geolocalização falhar ou nenhum setor estiver no raio, mostra **todos** os setores.
- A lista só é refeita quando o visitante **não mexeu no botão nos últimos ~20 s**,
  para o cursor não pular enquanto ele navega.
- Precisão observada: ±13 m. Serve para separar alas/andares, não salas vizinhas —
  raio sugerido de 20–30 m.

## Alertas

| Alerta | Origem | Texto (exemplo) |
|---|---|---|
| Foguete próximo | ESP-NOW (outro navegador perto) | "O dispositivo de Fulano está a 2 m de você!" |
| Evento próximo | Site (MQTT) | "Visita guiada está a 300 m de você." |
| Evento encerrando | Site (MQTT) | "Museu encerra em 30 minutos, visite enquanto há tempo!" |

Regras:
- **Foguete próximo só para o mesmo grupo**: o alerta aparece apenas quando o outro
  navegador é de um visitante do mesmo grupo (ex.: mesma família ou turma). Navegadores
  de outros grupos ou desconhecidos não geram alerta.
- **Entra por cima** de qualquer tela e guarda o estado da navegação.
- **Qualquer clique fecha** e restaura a tela anterior.
- **Fila**: se chegar outro alerta com um aberto, ele aparece depois que o atual for fechado.
- **Cooldown**: depois de fechado, o mesmo alerta (ex.: o mesmo foguete) não volta por ~2 min.
- **Expiração**: se ninguém fechar, some sozinho depois de ~30 s.

## Próximos passos (fora do MVP)

### 📍 "Você está aqui" (beacon do setor)

- Cada setor tem um totem (beacon BLE). O navegador percebe qual totem está mais forte
  e descobre em que sala o visitante está.
- Na lista de **Setores**, o setor atual aparece **primeiro, marcado com "📍 Você está aqui"**.
- O marcador só muda quando o visitante fica alguns segundos mais perto de outro totem,
  para não ficar pulando entre salas vizinhas.
- Sem totem por perto, a lista fica como no MVP (sem marcador).
- Mesma regra da navegação: a lista não é reordenada enquanto o visitante está mexendo no botão.
- Junta as duas localizações: o WiFi diz a ala/prédio (filtra a lista) e o beacon diz a sala
  (marca o setor atual).

## Pendências

- Telas de Setores e de Obra (curiosidades) que o Luis está fazendo ainda não estão no GitHub.
- Tamanho de uma curiosidade na tela (~4 linhas de ~28 letras): limitar o texto ou paginar
  dentro da mesma curiosidade? Decidir com o Luis.
- Futuro: mostrar na tela **Obra** a distância até ela pelo beacon BLE da obra.
