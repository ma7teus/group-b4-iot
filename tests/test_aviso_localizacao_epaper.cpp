// TESTE: aviso no ePaper baseado na localização (WiFi + API do Google)
// As telas do Luis continuam funcionando via MQTT (tela/4), e a tela 1
// também é acionada sozinha quando o ESP entra no raio de um evento simulado.
// [NOVO] A tela 3 é acionada sozinha quando outro foguete (ESP) chega perto,
// detectado via ESP-NOW (mesmo esquema do IOT26.ino) — ver verificarFoguetes().

// ===== [Luis + Meta 1] includes =====
#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <MQTT.h>
#include <GxEPD2_BW.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <GFButton.h>
#include <ArduinoJson.h>
#include <esp_now.h>   // [NOVO] proximidade entre foguetes
#include <esp_mac.h>

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
#error "Este codigo precisa do core ESP32 3.x (Ferramentas > Placa > Gerenciador de Placas > esp32)"
#endif

// ===== [Meta 1] credenciais (preencher localmente, nunca commitar) =====
const char* WIFI_SSID      = "";
const char* WIFI_PASSWORD  = "";
const char* GOOGLE_API_KEY = "";
const char* MQTT_USER      = "";
const char* MQTT_PASSWORD  = "";

// ===== [Luis] objetos de tela, botão e MQTT =====
GFButton botao(5);

U8G2_FOR_ADAFRUIT_GFX fontes;
GxEPD2_290_T94_V2 modeloTela(10, 14, 15, 16);
GxEPD2_BW<GxEPD2_290_T94_V2, GxEPD2_290_T94_V2::HEIGHT> tela(modeloTela);

WiFiClientSecure conexaoSegura;
MQTTClient mqtt(1000);

// ===== [Luis] estado das telas =====
int telaAtual = 0;
bool precisaDesenhar = false;

String nome = "";
int distancia = 0;
int minutos = 0;

String obras[3] = {"Obra A", "Obra B", "Obra C"};
int qtdObras = 3;
int obraSelecionada = 0;

unsigned long instantePressionou = 0;

// ===== [NOVO] liga/desliga as consultas à API do Google =====
// false: não faz scan WiFi nem chama a API; as telas via MQTT e o botão continuam funcionando.
const bool USAR_GEOLOCALIZACAO = true;

// ===== [NOVO] evento simulado =====
// Para calibrar: fique parado no local do evento, copie a lat/lng do Serial e cole aqui.
const char* EVENTO_NOME = "Evento X";
const double EVENTO_LAT = -22.9801097;
const double EVENTO_LNG = -43.2328824;
const double RAIO_M     = 8.0;    // dentro deste raio, mostra o aviso
const double MARGEM_M   = 4.0;   // histerese: só pode avisar de novo depois de sair de RAIO_M + MARGEM_M
bool avisado = false;

const unsigned long INTERVALO_MS = 15000;   // [Meta 1] uma consulta a cada 15 s
unsigned long ultimaConsulta = 0;

// ===== [NOVO] proximidade entre foguetes (ESP-NOW, baseado no IOT26.ino) =====
// As duas placas precisam estar na MESMA rede WiFi: o ESP-NOW usa o canal do roteador.
const bool  USAR_PROXIMIDADE = true;
const char* MEU_NOME = "Foguete 1";   // cada placa com um nome diferente (máx. 15 letras)

const int      RSSI_PERTO = -50;   // acima disso = "perto"
const int      RSSI_LONGE = -60;   // abaixo disso = "saiu de perto" (histerese)
const int      RSSI_1M    = -59;   // RSSI medido a 1 m (calibrar)
const uint32_t TIMEOUT_MS = 4000;  // sem ouvir o outro por esse tempo = sumiu
                                   // (maior que no IOT26.ino: o scan da geolocalização deixa o rádio surdo ~2-3 s)
const uint32_t FORGET_MS  = 30000; // sem ouvir por esse tempo = remove da tabela
const unsigned long INTERVALO_TELA_MS = 5000;   // não redesenha o ePaper a cada beacon

const int MAX_PEERS = 20;
uint8_t broadcastAddr[] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};

typedef struct {
  char nome[16];
} Msg;

struct Peer {
  // escritos pelo callback de recepção (acessar só com a trava)
  uint8_t  mac[6];
  char     nome[16];
  float    rssi;       // RSSI suavizado
  uint32_t lastSeen;
  // usado só pelo loop
  bool     perto;
};

Peer peers[MAX_PEERS];
volatile int nPeers = 0;
portMUX_TYPE peersMux = portMUX_INITIALIZER_UNLOCKED;

Msg msgSaida;
String fogueteMostrado = "";        // nome do foguete que está na tela 3 agora
int distanciaMostrada = -1;
unsigned long ultimoDesenhoFoguete = 0;


// ===== [Luis] desenho das telas =====
void desenharMoldura() {
  tela.drawRect(4, 4, 288, 120, GxEPD_BLACK);
  tela.drawRect(5, 5, 286, 118, GxEPD_BLACK);
  tela.drawRect(6, 6, 284, 116, GxEPD_BLACK);
}

void desenharIconeMuseu() {
  tela.fillTriangle(55, 22, 20, 49, 55, 48, GxEPD_BLACK);
  tela.fillTriangle(55, 22, 90, 49, 55, 48, GxEPD_BLACK);
  tela.fillRect(20, 48, 71, 2, GxEPD_BLACK);
  tela.fillRect(20, 52, 70, 6, GxEPD_BLACK);
  tela.fillRect(30, 60, 10, 25, GxEPD_BLACK);
  tela.fillRect(50, 60, 10, 25, GxEPD_BLACK);
  tela.fillRect(70, 60, 10, 25, GxEPD_BLACK);
  tela.fillRect(20, 88, 70, 5, GxEPD_BLACK);
  tela.fillRect(20, 95, 70, 4, GxEPD_BLACK);
}

void desenharIconeDispositivo() {
  tela.drawLine(83, 36, 82, 51, GxEPD_BLACK);
  tela.drawLine(84, 36, 83, 51, GxEPD_BLACK);
  tela.drawLine(82, 51, 54, 83, GxEPD_BLACK);
  tela.drawLine(83, 51, 55, 83, GxEPD_BLACK);
  tela.drawLine(54, 83, 46, 84, GxEPD_BLACK);
  tela.drawLine(54, 84, 46, 85, GxEPD_BLACK);
  tela.drawLine(46, 84, 35, 73, GxEPD_BLACK);
  tela.drawLine(46, 85, 35, 74, GxEPD_BLACK);
  tela.drawLine(35, 73, 36, 65, GxEPD_BLACK);
  tela.drawLine(34, 73, 35, 65, GxEPD_BLACK);
  tela.drawLine(36, 65, 68, 37, GxEPD_BLACK);
  tela.drawLine(36, 64, 68, 36, GxEPD_BLACK);
  tela.drawLine(68, 37, 83, 36, GxEPD_BLACK);
  tela.drawLine(68, 36, 83, 35, GxEPD_BLACK);

  tela.drawLine(64, 73, 64, 90, GxEPD_BLACK);
  tela.drawLine(65, 73, 65, 90, GxEPD_BLACK);
  tela.drawLine(64, 90, 55, 98, GxEPD_BLACK);
  tela.drawLine(64, 91, 55, 99, GxEPD_BLACK);
  tela.drawLine(55, 98, 54, 83, GxEPD_BLACK);
  tela.drawLine(56, 98, 55, 83, GxEPD_BLACK);
  tela.drawLine(46, 55, 30, 56, GxEPD_BLACK);
  tela.drawLine(46, 54, 30, 55, GxEPD_BLACK);
  tela.drawLine(30, 56, 21, 64, GxEPD_BLACK);
  tela.drawLine(29, 56, 20, 64, GxEPD_BLACK);
  tela.drawLine(21, 64, 36, 65, GxEPD_BLACK);
  tela.drawLine(21, 65, 36, 66, GxEPD_BLACK);

  tela.drawLine(38, 81, 29, 90, GxEPD_BLACK);
  tela.drawLine(39, 81, 30, 90, GxEPD_BLACK);
  tela.drawLine(34, 77, 24, 81, GxEPD_BLACK);
  tela.drawLine(34, 78, 24, 82, GxEPD_BLACK);
  tela.drawLine(42, 85, 38, 95, GxEPD_BLACK);
  tela.drawLine(43, 85, 39, 95, GxEPD_BLACK);

  tela.fillCircle(62, 57, 7, GxEPD_BLACK);
  tela.fillCircle(62, 57, 4, GxEPD_WHITE);
}

void desenharIconeObra() {
  tela.fillTriangle(55, 22, 27, 52, 55, 51, GxEPD_BLACK);
  tela.fillTriangle(55, 22, 83, 52, 55, 51, GxEPD_BLACK);
  tela.fillRect(27, 51, 57, 2, GxEPD_BLACK);
  tela.fillRect(45, 52, 21, 48, GxEPD_BLACK);
}

void escreverLinha(int y, String texto) {
  fontes.setFont( u8g2_font_helvB10_te );
  fontes.setFontMode(1);
  fontes.setCursor(110, y);
  fontes.print(texto);
}

void tela1() {   // Evento próximo (via MQTT ou via localização)
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeMuseu();
  escreverLinha(58, nome + " está a " + String(distancia));
  escreverLinha(78, "metros de você.");
  tela.display(true);
}

void tela2() {   // Evento encerrando
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeMuseu();
  escreverLinha(48, nome + " encerra em " + String(minutos));
  escreverLinha(68, "minutos, visite");
  escreverLinha(88, "enquanto há tempo!");
  tela.display(true);
}

void tela3() {   // Dispositivo de outra pessoa
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeDispositivo();
  escreverLinha(48, "O dispositivo de");
  escreverLinha(68, nome + " está a " + String(distancia));
  escreverLinha(88, "metros de você!");
  tela.display(true);
}

void tela4() {   // Seleção de obras
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();

  fontes.setFont( u8g2_font_helvB12_te );
  fontes.setFontMode(1);
  fontes.setCursor(20, 28);
  fontes.print("Selecione a obra:");
  tela.drawLine(14, 36, 282, 36, GxEPD_BLACK);

  fontes.setFont( u8g2_font_helvB10_te );
  fontes.setFontMode(1);
  for (int i = 0; i < qtdObras; i++) {
    fontes.setCursor(40, 60 + i * 22);
    fontes.print(obras[i]);
  }

  tela.fillCircle(26, 55 + obraSelecionada * 22, 5, GxEPD_BLACK);
  tela.display(true);
}

void tela5() {   // Distância até a obra
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeObra();
  escreverLinha(58, nome + " está a " + String(distancia));
  escreverLinha(78, "metros de você.");
  tela.display(true);
}

void telaVazia() {   // [NOVO] só a moldura, usada ao sair do raio do evento
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  tela.display(true);
}

void desenharTelaAtual() {
  if (telaAtual == 0) { telaVazia(); }
  if (telaAtual == 1) { tela1(); }
  if (telaAtual == 2) { tela2(); }
  if (telaAtual == 3) { tela3(); }
  if (telaAtual == 4) { tela4(); }
  if (telaAtual == 5) { tela5(); }
}


// ===== [Luis] conexões (agora usando as constantes de credenciais) =====
void reconectarWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Conectando ao WiFi...");
    while (WiFi.status() != WL_CONNECTED) {
      Serial.print(".");
      delay(1000);
    }
    Serial.print("conectado!\nEndereço IP: ");
    Serial.println(WiFi.localIP());
  }
}

void reconectarMQTT() {
  if (!mqtt.connected()) {
    Serial.print("Conectando MQTT...");
    while (!mqtt.connected()) {
      mqtt.connect("mateus-aviso-local", MQTT_USER, MQTT_PASSWORD);
      Serial.print(".");
      delay(1000);
    }
    Serial.println(" conectado!");

    mqtt.subscribe("tela/4");
  }
}


// ===== [Luis] telas comandadas via MQTT =====
/*
    {"tela":1, "nome":"Evento X", "distancia":300}
    {"tela":2, "nome":"Evento Y", "minutos":30}
    {"tela":3, "nome":"Fulano",   "distancia":100}
    {"tela":4, "obras":["Obra A", "Obra B", "Obra C"]}
    {"tela":5, "nome":"Obra A",   "distancia":50}
*/
void recebeuMensagem(String topico, String conteudo) {
  Serial.println(topico + ": " + conteudo);

  if (topico == "tela/4") {
    JsonDocument recebido;
    deserializeJson(recebido, conteudo);

    telaAtual = recebido["tela"];

    if (telaAtual == 1 || telaAtual == 3 || telaAtual == 5) {
      String nomeRecebido = recebido["nome"];
      nome = nomeRecebido;
      distancia = recebido["distancia"];
    }

    if (telaAtual == 2) {
      String nomeRecebido = recebido["nome"];
      nome = nomeRecebido;
      minutos = recebido["minutos"];
    }

    if (telaAtual == 4) {
      qtdObras = recebido["obras"].size();
      if (qtdObras > 3) {
        qtdObras = 3;
      }
      for (int i = 0; i < qtdObras; i++) {
        String obra = recebido["obras"][i];
        obras[i] = obra;
      }
      obraSelecionada = 0;
    }

    precisaDesenhar = true;
  }
}


// ===== [Luis] botão (navegação na tela 4) =====
void botaoPressionado(GFButton& botaoDoEvento) {
  Serial.println("Botão foi pressionado!");
  instantePressionou = millis();
}

void botaoSolto(GFButton& botaoDoEvento) {
  Serial.println("Botão foi solto!");

  if (telaAtual == 4) {
    unsigned long instanteAtual = millis();

    if (instanteAtual > instantePressionou + 1000) {
      JsonDocument dados;
      dados["indice"] = obraSelecionada;
      dados["obra"] = obras[obraSelecionada];

      String textoJson;
      serializeJson(dados, textoJson);
      mqtt.publish("escolha/4", textoJson);
      Serial.println("Escolha enviada: " + textoJson);
    } else {
      obraSelecionada = obraSelecionada + 1;
      if (obraSelecionada >= qtdObras) {
        obraSelecionada = 0;
      }
      precisaDesenhar = true;
    }
  }
}


// ===== [Meta 1] localização via WiFi + API do Google =====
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
  client.setInsecure();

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


// ===== [NOVO] distância entre dois pontos (fórmula de Haversine), em metros =====
double distanciaMetros(double lat1, double lng1, double lat2, double lng2) {
  const double RAIO_TERRA = 6371000.0;
  double dLat = radians(lat2 - lat1);
  double dLng = radians(lng2 - lng1);
  double a = sin(dLat / 2) * sin(dLat / 2) +
             cos(radians(lat1)) * cos(radians(lat2)) * sin(dLng / 2) * sin(dLng / 2);
  return 2 * RAIO_TERRA * atan2(sqrt(a), sqrt(1 - a));
}


// ===== [NOVO] verifica se entramos no raio do evento e aciona a tela 1 =====
void verificarProximidade() {
  String body;
  double lat, lng;
  float accuracy;

  if (!montarBodyGoogle(body) || !consultarGoogle(body, lat, lng, accuracy)) {
    return;
  }

  double d = distanciaMetros(lat, lng, EVENTO_LAT, EVENTO_LNG);
  Serial.printf("Posição: %.6f, %.6f (±%.0f m) | distância ao evento: %.0f m\n",
                lat, lng, accuracy, d);

  if (d < RAIO_M && !avisado) {
    nome = EVENTO_NOME;
    distancia = (int)(round(d / 10.0) * 10);   // arredonda para dezenas: o WiFi erra dezenas de metros
    telaAtual = 1;
    precisaDesenhar = true;
    avisado = true;
    Serial.println("Dentro do raio: aviso mostrado na tela 1");
  }

  if (d > RAIO_M + MARGEM_M && avisado) {
    avisado = false;
    Serial.println("Saiu do raio: aviso liberado de novo");

    // só limpa se a tela ainda for o nosso aviso (não apaga uma tela que veio via MQTT)
    if (telaAtual == 1 && nome == EVENTO_NOME) {
      telaAtual = 0;
      precisaDesenhar = true;
    }
  }
}


// ===== [NOVO] proximidade entre foguetes via ESP-NOW (baseado no IOT26.ino) =====

// RSSI → metros (mesma fórmula do test_ble_cliente.cpp)
float calcularDistancia(float potenciaSinal) {
  if (potenciaSinal == 0) {
    return -1.0;
  }
  float razao = potenciaSinal / RSSI_1M;
  float d;
  if (razao < 1.0) {
    d = pow(razao, 10);
  } else {
    d = (0.89976) * pow(razao, 7.7095) + 0.111;
  }
  return d;
}

// chamar com a trava já pega
Peer* getPeerLocked(const uint8_t* mac) {
  for (int i = 0; i < nPeers; i++) {
    if (memcmp(peers[i].mac, mac, 6) == 0) return &peers[i];
  }
  if (nPeers >= MAX_PEERS) return nullptr;
  Peer& p = peers[nPeers];
  memset(&p, 0, sizeof(p));
  memcpy(p.mac, mac, 6);
  p.rssi = -90;
  nPeers = nPeers + 1;
  return &p;
}

// callback do ESP-NOW: roda fora do loop, então só atualiza a tabela (sem Serial)
void onRecv(const esp_now_recv_info_t* info, const uint8_t* data, int len) {
  if (len != sizeof(Msg)) return;
  Msg in;
  memcpy(&in, data, sizeof(in));
  in.nome[sizeof(in.nome) - 1] = '\0';

  portENTER_CRITICAL(&peersMux);
  Peer* p = getPeerLocked(info->src_addr);
  if (p) {
    memcpy(p->nome, in.nome, sizeof(p->nome));
    p->rssi = p->rssi * 0.7f + info->rx_ctrl->rssi * 0.3f;   // média móvel
    p->lastSeen = millis();
  }
  portEXIT_CRITICAL(&peersMux);
}

void enviarBeacon() {
  esp_now_send(broadcastAddr, (uint8_t*)&msgSaida, sizeof(msgSaida));
}

void iniciarEspNow() {
  strncpy(msgSaida.nome, MEU_NOME, sizeof(msgSaida.nome) - 1);
  msgSaida.nome[sizeof(msgSaida.nome) - 1] = '\0';

  if (esp_now_init() != ESP_OK) {
    Serial.println("Erro no esp_now_init");
    return;
  }
  esp_now_register_recv_cb(onRecv);

  esp_now_peer_info_t peer = {};
  memcpy(peer.peer_addr, broadcastAddr, 6);
  esp_now_add_peer(&peer);

  Serial.printf("Eu sou %s (canal WiFi %d)\n", msgSaida.nome, WiFi.channel());
}

// Remove da tabela quem não é ouvido há muito tempo.
void forgetOldPeers(uint32_t agora) {
  portENTER_CRITICAL(&peersMux);
  for (int i = 0; i < nPeers; ) {
    if ((int32_t)(agora - peers[i].lastSeen) > (int32_t)FORGET_MS) {
      peers[i] = peers[nPeers - 1];
      nPeers = nPeers - 1;
    } else {
      i++;
    }
  }
  portEXIT_CRITICAL(&peersMux);
}

// Atualiza quem está perto e mostra o mais próximo na tela 3.
void verificarFoguetes() {
  static uint32_t ultimoLog = 0, ultimoForget = 0;
  uint32_t agora = millis();

  String maisPertoNome = "";
  float  maisPertoRssi = -1000;
  bool   log = (agora - ultimoLog > 1000);
  if (log) ultimoLog = agora;

  for (int i = 0; i < nPeers; i++) {
    // copia os dados do callback com a trava pega
    portENTER_CRITICAL(&peersMux);
    if (i >= nPeers) { portEXIT_CRITICAL(&peersMux); break; }
    float    rssi     = peers[i].rssi;
    uint32_t lastSeen = peers[i].lastSeen;
    char     nomePeer[16];
    memcpy(nomePeer, peers[i].nome, sizeof(nomePeer));
    portEXIT_CRITICAL(&peersMux);

    Peer& p = peers[i];
    bool vivo = (int32_t)(agora - lastSeen) < (int32_t)TIMEOUT_MS;

    // detecção de proximidade com histerese
    if (!p.perto && vivo && rssi > RSSI_PERTO) {
      p.perto = true;
      Serial.printf(">>> %s CHEGOU PERTO! (rssi %.0f)\n", nomePeer, rssi);
    } else if (p.perto && (!vivo || rssi < RSSI_LONGE)) {
      p.perto = false;
      Serial.printf("<<< %s se afastou\n", nomePeer);
    }

    if (p.perto && rssi > maisPertoRssi) {
      maisPertoRssi = rssi;
      maisPertoNome = nomePeer;
    }

    if (log) {
      Serial.printf("  %s rssi=%.0f ~%.1f m %s\n", nomePeer, rssi,
                    calcularDistancia(rssi), p.perto ? "[PERTO]" : "");
    }
  }

  if (maisPertoNome != "") {
    int d = (int)round(calcularDistancia(maisPertoRssi));
    if (d < 1) d = 1;

    bool novoEncontro = (maisPertoNome != fogueteMostrado);
    bool nossaTela    = (telaAtual == 3 && nome == fogueteMostrado);
    bool atualizar    = nossaTela && d != distanciaMostrada &&
                        millis() - ultimoDesenhoFoguete >= INTERVALO_TELA_MS;

    // novo encontro sempre aparece; depois só atualiza a distância se a tela 3 ainda for nossa
    if (novoEncontro || atualizar) {
      nome = maisPertoNome;
      distancia = d;
      telaAtual = 3;
      precisaDesenhar = true;
      fogueteMostrado = maisPertoNome;
      distanciaMostrada = d;
      ultimoDesenhoFoguete = millis();
    }
  } else if (fogueteMostrado != "") {
    // ninguém mais perto: só limpa se a tela ainda for o nosso aviso (não apaga tela do MQTT)
    if (telaAtual == 3 && nome == fogueteMostrado) {
      telaAtual = 0;
      precisaDesenhar = true;
    }
    fogueteMostrado = "";
    distanciaMostrada = -1;
  }

  if (agora - ultimoForget > 5000) {
    ultimoForget = agora;
    forgetOldPeers(agora);
  }
}


// ===== [Luis] setup (+ consulta imediata da Meta 1) =====
void setup() {
  Serial.begin(115200); delay(500);
  Serial.println("Aviso por localização + telas via MQTT");

  tela.init();
  tela.setRotation(3);
  tela.fillScreen(GxEPD_WHITE);
  tela.display(true);

  fontes.begin(tela);
  fontes.setForegroundColor(GxEPD_BLACK);

  reconectarWiFi();
  if (USAR_PROXIMIDADE) {
    iniciarEspNow();   // [NOVO] depois do WiFi: o ESP-NOW usa o canal do roteador
  }
  conexaoSegura.setInsecure();   // sem certificados.h, para o arquivo funcionar sozinho
  mqtt.begin("mqtt.janks.dev.br", 8883, conexaoSegura);
  mqtt.onMessage(recebeuMensagem);
  mqtt.setKeepAlive(10);
  mqtt.setWill("status/4", "offline");
  reconectarMQTT();

  botao.setPressHandler(botaoPressionado);
  botao.setReleaseHandler(botaoSolto);

  ultimaConsulta = millis() - INTERVALO_MS;   // [Meta 1] faz a primeira consulta logo ao ligar
}


// ===== [Luis] loop (+ timer da localização) =====
void loop() {
  botao.process();
  reconectarWiFi();
  reconectarMQTT();
  mqtt.loop();

  // [NOVO] a cada 30 s, verifica a proximidade do evento
  if (USAR_GEOLOCALIZACAO && millis() - ultimaConsulta >= INTERVALO_MS) {
    ultimaConsulta = millis();
    verificarProximidade();
  }

  // [NOVO] beacon ESP-NOW ~6x por segundo + verifica foguetes por perto
  if (USAR_PROXIMIDADE) {
    static uint32_t ultimoBeacon = 0;
    static uint32_t intervaloBeacon = 150;
    if (millis() - ultimoBeacon > intervaloBeacon) {
      ultimoBeacon = millis();
      intervaloBeacon = 150 + random(0, 50);   // jitter para as placas não colidirem
      enviarBeacon();
    }
    verificarFoguetes();
  }

  if (precisaDesenhar) {
    precisaDesenhar = false;
    desenharTelaAtual();
  }
}
