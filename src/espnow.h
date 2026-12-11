// espnow.h: proximidade entre navegadores (beacon ESP-NOW) e o alerta "dispositivo perto".
// Usa: dados.h, conexao_mqtt.h (buscarDispositivo)

// docs/requisitos-tecnicos.md, seção 2. Os valores de RSSI são iniciais: calibrar com as placas.
const bool USAR_ESPNOW = true;
// true: só alerta para vizinho cadastrado em museu/dispositivos E do mesmo grupo (docs/ux.md).
// false (teste): alerta para qualquer navegador rodando este código; usa o nome cadastrado
//               ou, se não houver, o final do MAC.
const bool FILTRAR_GRUPO = false;

const int      RSSI_PERTO = -50;   // acima disso = "perto"
const int      RSSI_LONGE = -60;   // abaixo disso = "saiu de perto" (histerese)
const int      RSSI_1M    = -59;   // RSSI medido a 1 m (calibrar)
const uint32_t TIMEOUT_MS = 4000;  // sem ouvir o vizinho por esse tempo = se afastou
                                   // (o scan do Google deixa o rádio surdo ~2-3 s)
const uint32_t FORGET_MS  = 30000; // sem ouvir por esse tempo = remove da tabela

const int MAX_VIZINHOS = 20;
uint8_t broadcastAddr[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

// O beacon só leva uma marca fixa, para ignorar ESP-NOW de outros projetos.
// Quem mandou é identificado pelo MAC de origem, que o ESP-NOW entrega em toda mensagem.
typedef struct {
  char marca[4];   // "NAVB" (navegador do grupo B4)
} Beacon;
const Beacon BEACON = {{'N', 'A', 'V', 'B'}};

struct Vizinho {
  // escritos pelo callback de recepção (acessar só com a trava)
  uint8_t  mac[6];
  float    rssi;       // RSSI suavizado
  uint32_t lastSeen;
  // usado só pelo loop
  bool     perto;
};

Vizinho vizinhos[MAX_VIZINHOS];
volatile int nVizinhos = 0;
portMUX_TYPE vizinhosMux = portMUX_INITIALIZER_UNLOCKED;

// [Aviv] RSSI → metros (mesma fórmula do test_ble_cliente.cpp, Teoria03)
float calcularDistancia(float potenciaSinal) {
  if (potenciaSinal == 0) {
    return -1.0;
  }
  float razao = potenciaSinal / RSSI_1M;
  if (razao < 1.0) {
    return pow(razao, 10);
  }
  return (0.89976) * pow(razao, 7.7095) + 0.111;
}

String textoMac(const uint8_t* mac) {
  char texto[18];
  snprintf(texto, sizeof(texto), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(texto);
}

// [Aviv] chamar com a trava já pega
Vizinho* getVizinhoLocked(const uint8_t* mac) {
  for (int i = 0; i < nVizinhos; i++) {
    if (memcmp(vizinhos[i].mac, mac, 6) == 0) return &vizinhos[i];
  }
  if (nVizinhos >= MAX_VIZINHOS) return nullptr;
  Vizinho& v = vizinhos[nVizinhos];
  memset(&v, 0, sizeof(v));
  memcpy(v.mac, mac, 6);
  v.rssi = -90;
  nVizinhos = nVizinhos + 1;
  return &v;
}

// [Aviv] callback do ESP-NOW: roda fora do loop, então só atualiza a tabela (sem Serial)
void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len != sizeof(Beacon) || memcmp(data, BEACON.marca, sizeof(BEACON.marca)) != 0) return;

  portENTER_CRITICAL(&vizinhosMux);
  Vizinho* v = getVizinhoLocked(info->src_addr);
  if (v) {
    v->rssi = v->rssi * 0.7f + info->rx_ctrl->rssi * 0.3f;   // média móvel
    v->lastSeen = millis();
  }
  portEXIT_CRITICAL(&vizinhosMux);
}

void enviarBeacon() {
  esp_now_send(broadcastAddr, (const uint8_t*) &BEACON, sizeof(BEACON));
}

// chamar depois de conectar o WiFi: o ESP-NOW usa o canal do roteador
void iniciarEspNow() {
  WiFi.setSleep(false);   // sem economia de energia no rádio: senão perde beacons dos vizinhos

  if (esp_now_init() != ESP_OK) {
    Serial.println("Erro no esp_now_init");
    return;
  }
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, broadcastAddr, 6);
  esp_now_add_peer(&peer);

  Serial.printf("ESP-NOW pronto: MAC %s, canal WiFi %d\n", WiFi.macAddress().c_str(), WiFi.channel());
}

// [Aviv] remove da tabela quem não é ouvido há muito tempo
void esquecerVizinhosAntigos(uint32_t agora) {
  portENTER_CRITICAL(&vizinhosMux);
  for (int i = 0; i < nVizinhos; ) {
    if ((int32_t)(agora - vizinhos[i].lastSeen) > (int32_t)FORGET_MS) {
      vizinhos[i] = vizinhos[nVizinhos - 1];
      nVizinhos = nVizinhos - 1;
    } else {
      i++;
    }
  }
  portEXIT_CRITICAL(&vizinhosMux);
}

// [NOVO] decide se um vizinho que chegou perto merece alerta, e com qual nome
bool vizinhoGeraAlerta(const String& mac, String& nome) {
  int d = buscarDispositivo(mac);
  if (FILTRAR_GRUPO) {
    if (d < 0 || meuGrupo == "" || dispositivos[d].grupo != meuGrupo) return false;
  }
  if (d >= 0 && dispositivos[d].nome != "") {
    nome = dispositivos[d].nome;
  } else if (d >= 0) {
    nome = dispositivos[d].id;            // cadastrado, mas sem empréstimo
  } else {
    nome = "..." + mac.substring(9);      // não cadastrado: final do MAC (ex.: ...0C:6A:A4)
  }
  return true;
}

// [Aviv, adaptado] atualiza quem está perto; quem PASSA de longe para perto abre o alerta 3.
// Só dispara na transição: depois de fechado, o alerta só volta se o vizinho se afastar e voltar.
void verificarVizinhos() {
  static uint32_t ultimoLog = 0, ultimoForget = 0;
  uint32_t agora = millis();
  bool log = (agora - ultimoLog > 1000);
  if (log) ultimoLog = agora;

  for (int i = 0; i < nVizinhos; i++) {
    // copia os dados do callback com a trava pega
    portENTER_CRITICAL(&vizinhosMux);
    if (i >= nVizinhos) { portEXIT_CRITICAL(&vizinhosMux); break; }
    float    rssi     = vizinhos[i].rssi;
    uint32_t lastSeen = vizinhos[i].lastSeen;
    uint8_t  mac[6];
    memcpy(mac, vizinhos[i].mac, 6);
    portEXIT_CRITICAL(&vizinhosMux);

    Vizinho& v = vizinhos[i];
    // durante o scan da posição (e logo depois) o rádio esteve surdo: não conta como "se afastou"
    uint32_t ouvido = (int32_t)(fimDoScan - lastSeen) > 0 ? fimDoScan : lastSeen;
    bool vivo = escaneando || (int32_t)(agora - ouvido) < (int32_t)TIMEOUT_MS;
    String macTexto = textoMac(mac);

    // detecção de proximidade com histerese
    if (!v.perto && vivo && rssi > RSSI_PERTO) {
      v.perto = true;
      Serial.printf(">>> %s CHEGOU PERTO (rssi %.0f)\n", macTexto.c_str(), rssi);

      String nome;
      if (vizinhoGeraAlerta(macTexto, nome)) {
        int metros = (int) round(calcularDistancia(rssi));
        if (metros < 1) metros = 1;
        alerta = 3;
        alertaNome = nome;
        alertaValor = metros;
        precisaDesenhar = true;
        Serial.println("Alerta: dispositivo de " + nome + " a " + String(metros) + " m");
      } else {
        Serial.println("    sem alerta: não cadastrado ou de outro grupo");
      }
    } else if (v.perto && (!vivo || rssi < RSSI_LONGE)) {
      v.perto = false;
      Serial.printf("<<< %s se afastou\n", macTexto.c_str());
    }

    if (log) {
      Serial.printf("  vizinho %s rssi=%.0f ~%.1f m %s\n", macTexto.c_str(), rssi,
                    calcularDistancia(rssi), v.perto ? "[PERTO]" : "");
    }
  }

  if (agora - ultimoForget > 5000) {
    ultimoForget = agora;
    esquecerVizinhosAntigos(agora);
  }
}
