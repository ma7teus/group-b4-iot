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
bool montarBodyGoogle(String& body) {
  int n = WiFi.scanNetworks();
  if (n <= 0) {
    Serial.println("Nenhuma rede encontrada");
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

// [Menu] pergunta ao Google onde estamos; se falhar, fica com a posição anterior.
// shortcut: só ao escolher "Setores próximos" (leva uns 3 s); atualizar de tempos em tempos fica para depois.
void atualizarPosicao() {
  if (posicaoSimulada) {
    Serial.printf("Usando a posição simulada (%.6f, %.6f)\n", minhaLat, minhaLng);
    return;
  }
  String body;
  double lat, lng;
  float precisao;
  if (montarBodyGoogle(body) && consultarGoogle(body, lat, lng, precisao)) {
    minhaLat = lat;
    minhaLng = lng;
    Serial.printf("Estou em (%.6f, %.6f), precisão %.0f m\n", lat, lng, precisao);
  }
}
