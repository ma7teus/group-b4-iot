// localizacao.h: onde o navegador está (WiFi + API do Google) e quais setores estão perto.
// Usa: dados.h

bool soProximos = false;   // escolheu "Setores próximos" no menu
bool achouProximos = false;
double minhaLat = 0, minhaLng = 0;   // posição pelo Google (0 = desconhecida)
// shortcut: posição simulada só para testar parado; vale para todos os navegadores que assinam o tópico.
bool posicaoSimulada = false;

// [Aviv] distância entre dois pontos (fórmula de Haversine), em metros
double distanciaMetros(double lat1, double lng1, double lat2, double lng2) {
  const double RAIO_TERRA = 6371000.0;
  double dLat = radians(lat2 - lat1);
  double dLng = radians(lng2 - lng1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(radians(lat1)) * cos(radians(lat2)) * sin(dLng / 2) * sin(dLng / 2);
  return 2 * RAIO_TERRA * atan2(sqrt(a), sqrt(1 - a));
}

double distanciaAte(int i) {
  return distanciaMetros(minhaLat, minhaLng, setores[i].lat, setores[i].lng);
}

// [Menu] monta visiveis[]: todos os setores, ou só os que estão dentro do raio, do mais perto ao mais
// longe (docs/ux.md). Sem posição ou sem nenhum setor no raio, mostra todos.
void montarLista(int idParaMarcar) {
  qtdVisiveis = 0;
  if (soProximos && minhaLat != 0) {
    for (int i = 0; i < qtdSetores; i++) {
      if (setores[i].lat == 0 || distanciaAte(i) > setores[i].raio) continue;
      int j = qtdVisiveis++;
      while (j > 0 && distanciaAte(visiveis[j - 1]) > distanciaAte(i)) {   // insere em ordem
        visiveis[j] = visiveis[j - 1];
        j--;
      }
      visiveis[j] = i;
    }
  }
  achouProximos = qtdVisiveis > 0;
  if (!achouProximos) {
    for (int i = 0; i < qtdSetores; i++) visiveis[i] = i;
    qtdVisiveis = qtdSetores;
  }

  setorMarcado = 0;   // mantém marcado o mesmo setor, se ele continua na lista
  for (int k = 0; k < qtdVisiveis; k++) {
    if (setores[visiveis[k]].id == idParaMarcar) setorMarcado = k;
  }
}


// ===== [Aviv] localização via WiFi + API do Google =====
// n = resultado do scan (WiFi.scanComplete)
bool montarBodyGoogle(int n, String& body) {
  if (n <= 0) {
    Serial.println("Nenhuma rede encontrada");
    WiFi.scanDelete();
    return false;
  }

  JsonDocument envio;
  envio["considerIp"] = false;
  JsonArray redes = envio["wifiAccessPoints"].to<JsonArray>();

  for (int i = 0; i < n && i < 15; i++) {
    JsonObject rede = redes.add<JsonObject>();
    rede["macAddress"]     = WiFi.BSSIDstr(i);
    rede["signalStrength"] = WiFi.RSSI(i);
    rede["channel"]        = WiFi.channel(i);
  }
  WiFi.scanDelete();

  serializeJson(envio, body);
  return true;
}

bool consultarGoogle(const String& body, double& lat, double& lng, float& accuracy) {
  WiFiClientSecure client;
  client.setInsecure();   // shortcut: sem certificado do Google; pôr o GTS Root R1 no certificados.h se for para produção

  HTTPClient http;
  http.begin(client, String("https://www.googleapis.com/geolocation/v1/geolocate?key=") + GOOGLE_API_KEY);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(10000);
  int code = http.POST(body);
  String resposta = http.getString();
  http.end();

  Serial.printf("HTTP %d\n", code);
  if (code != 200) {
    Serial.println("Erro: " + resposta);
    return false;
  }

  JsonDocument retorno;
  if (deserializeJson(retorno, resposta)) {
    Serial.println("Resposta inválida");
    return false;
  }

  lat = retorno["location"]["lat"];
  lng = retorno["location"]["lng"];
  accuracy = retorno["accuracy"];
  return true;
}

// ===== [Posição] atualizada sozinha a cada 2 min =====
// O scan do WiFi roda em segundo plano (WiFi.scanNetworks(true)); só a consulta ao Google (~1 s) trava
// o loop. A cada posição nova o navegador publica o setor onde está (publicarPosicao, conexao_mqtt.h).
// Se o Google falhar, fica com a posição anterior.
const uint32_t INTERVALO_POSICAO_MS = 120000;
bool escaneando = false;    // scan rodando: o rádio troca de canal e o ESP-NOW fica surdo (ver espnow.h)
uint32_t fimDoScan = 0;
bool posicaoAgora = true;   // atualizar já: no boot e quando chega uma posição simulada

// setor onde estou: o mais perto com a posição dentro do raio (0 = nenhum ou posição desconhecida)
int setorOndeEstou() {
  if (minhaLat == 0) return 0;
  int melhor = -1;
  for (int i = 0; i < qtdSetores; i++) {
    if (setores[i].lat == 0 || distanciaAte(i) > setores[i].raio) continue;
    if (melhor < 0 || distanciaAte(i) < distanciaAte(melhor)) melhor = i;
  }
  return melhor < 0 ? 0 : setores[melhor].id;
}

// chamado no loop; devolve true quando tem posição nova (para publicar e redesenhar)
bool acompanharPosicao() {
  static uint32_t ultima = 0;
  if (escaneando) {
    int n = WiFi.scanComplete();
    if (n == WIFI_SCAN_RUNNING) return false;
    escaneando = false;
    String body;
    double lat, lng;
    float precisao;
    if (montarBodyGoogle(n, body) && consultarGoogle(body, lat, lng, precisao) && !posicaoSimulada) {
      minhaLat = lat;
      minhaLng = lng;
      Serial.printf("Estou em (%.6f, %.6f), precisão %.0f m\n", lat, lng, precisao);
    }
    fimDoScan = millis();
    return true;   // publica mesmo se o Google falhou: o site atualiza o "visto agora"
  }
  if (!posicaoAgora && millis() - ultima < INTERVALO_POSICAO_MS) return false;
  posicaoAgora = false;
  ultima = millis();
  if (posicaoSimulada) return true;
  escaneando = WiFi.scanNetworks(true) == WIFI_SCAN_RUNNING;
  return false;
}
