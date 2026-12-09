// TESTE: navegação passiva do navegador (etapa 2: dados do site pelo MQTT)
// Segue docs/ux.md: Menu (tela inicial) -> Setores -> Obras do setor -> Obra (curiosidades).
// Menu: "Todos os setores" ou "Setores próximos" (posição pelo WiFi + API do Google,
// como no tests/test_aviso_localizacao_epaper.cpp; mostra os setores dentro do raio, do mais perto ao mais longe).
// Teste parado: publicar {"lat": .., "lng": ..} em museu/posicao-teste troca a posição do Google por essa;
// mensagem vazia volta a usar o Google.
// Alertas (docs/ux.md): tela/4 com {"tela": 1, "nome", "distancia"} (evento perto) ou
// {"tela": 2, "nome", "minutos"} (encerrando) aparece por cima de qualquer tela; qualquer clique fecha
// e volta para onde estava. Desenho das telas 1 e 2 do Luis (tests/telas_wepaper_mqtt.cpp).
// Os dados chegam pelos tópicos retidos do site (docs/requisitos-tecnicos.md, seção 1):
//   museu/setores             assinado ao conectar
//   museu/dispositivos        assinado ao conectar (acha este navegador pelo MAC)
//   museu/setores/{id}/obras  assinado ao entrar no setor, cancelado ao voltar
// Como são retidas, chegam logo depois do subscribe, sem pedir nada ao site.
// Para compilar: certificados.h (o mesmo do telas_wepaper_mqtt.cpp) ao lado deste arquivo
// e as senhas de WiFi, MQTT e a chave do Google preenchidas só na sua cópia.
//
// Joystick (botões do kit): cima (GPIO 1) / baixo (GPIO 2) -> item ou curiosidade anterior / próxima
// Botão do meio (GPIO 5):
//   um clique     -> escolher no menu / entrar no setor / abrir a obra
//   dois cliques  -> voltar uma tela
// Com um alerta aberto, qualquer um deles fecha o alerta.

// ===== includes =====
#include <Arduino.h>
#include <GxEPD2_BW.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <GFButton.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <MQTT.h>
#include <HTTPClient.h>
#include "certificados.h"

// ===== [Luis] tela e botão =====
GFButton botao(5);
GFButton cima(1);
GFButton baixo(2);

U8G2_FOR_ADAFRUIT_GFX fontes;
GxEPD2_290_T94_V2 modeloTela(10, 14, 15, 16);
GxEPD2_BW<GxEPD2_290_T94_V2, GxEPD2_290_T94_V2::HEIGHT> tela(modeloTela);


// ===== [etapa 2] WiFi e MQTT =====
// Preencher só na sua cópia, nunca commitar.
const char* WIFI_REDE    = "";
const char* WIFI_SENHA   = "";
const char* MQTT_USUARIO = "";
const char* MQTT_SENHA   = "";
const char* GOOGLE_API_KEY = "";

WiFiClientSecure conexaoSegura;
// shortcut: mensagem de até 4 KB (o plano pede ~4096); se um setor tiver muitas obras longas, aumente aqui.
MQTTClient mqtt(4096);

int setorAberto = 0;     // setor cujas obras a tela quer (0 = nenhum)
int setorAssinado = 0;   // setor cujas obras estão assinadas no broker

String topicoObras(int idSetor) {
  return "museu/setores/" + String(idSetor) + "/obras";
}


// ===== [NOVO] dados carregados (variáveis globais) =====
const int MAX_SETORES = 10;
const int MAX_OBRAS = 10;
const int MAX_CURIOSIDADES = 5;

struct Setor {
  int id;
  String nome;
  double lat, lng;   // [etapa 2] posição do setor (0 = sem posição na planta)
  int raio;          // metros
};

struct Obra {
  int id;
  String nome;
  String curiosidades[MAX_CURIOSIDADES];
  int qtdCuriosidades;
  double lat, lng;   // [etapa 2] posição da obra (ou do setor, se ela não tiver)
};

Setor setores[MAX_SETORES];
int qtdSetores = 0;

Obra obras[MAX_OBRAS];   // só as obras do setor aberto
int qtdObras = 0;


// ===== [NOVO] estado da navegação =====
const int TELA_SETORES = 0;
const int TELA_OBRAS   = 1;
const int TELA_OBRA    = 2;
const int TELA_MENU    = 3;

int telaAtual = TELA_MENU;
int opcaoMenu = 0;       // 0 = Todos os setores, 1 = Setores próximos
int setorMarcado = 0;    // posição em visiveis[]
int obraMarcada = 0;
int curiosidadeAtual = 0;
bool precisaDesenhar = false;

// [etapa 2] este navegador em museu/dispositivos, achado pelo MAC
// shortcut: guarda só este navegador; o ESP-NOW vai precisar da lista inteira (grupo dos vizinhos).
String meuId = "";
String meuNome = "";    // visitante com o navegador ("" = sem empréstimo)
String meuGrupo = "";

// [Alertas] alerta aberto por cima da navegação (0 = nenhum, 1 = evento perto, 2 = encerrando)
// shortcut: um alerta novo substitui o aberto; fila e cooldown do docs/ux.md ficam para depois.
int alerta = 0;
String alertaNome = "";
int alertaValor = 0;   // metros (alerta 1) ou minutos (alerta 2)

// [Menu] setores que aparecem na tela, como índices de setores[], na ordem mostrada
bool soProximos = false;   // escolheu "Setores próximos" no menu
bool achouProximos = false;
double minhaLat = 0, minhaLng = 0;   // posição pelo Google (0 = desconhecida)
// shortcut: posição simulada só para testar parado; vale para todos os navegadores que assinam o tópico.
bool posicaoSimulada = false;
int visiveis[MAX_SETORES];
int qtdVisiveis = 0;


// ===== [etapa 2] voltar para Setores =====
// Não chama unsubscribe aqui: isto pode rodar dentro do callback de mensagem, onde o arduino-mqtt
// não recomenda usar o cliente. O loop vê setorAberto = 0 e cancela a assinatura das obras.
void voltarParaSetores() {
  setorAberto = 0;
  telaAtual = TELA_SETORES;
  precisaDesenhar = true;
}

int indiceDoSetor(int id) {
  for (int i = 0; i < qtdSetores; i++) {
    if (setores[i].id == id) return i;
  }
  return -1;
}

int idMarcado() {
  return qtdVisiveis > 0 ? setores[visiveis[setorMarcado]].id : 0;
}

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


// ===== [NOVO] leitura do JSON que chega pelo MQTT =====
void carregarSetores(const String& json) {
  int marcadoAntes = idMarcado();
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    Serial.println("JSON de setores inválido");
    return;
  }

  qtdSetores = 0;
  for (JsonObject s : doc["setores"].as<JsonArray>()) {
    if (qtdSetores >= MAX_SETORES) break;
    Setor& setor = setores[qtdSetores];
    setor.id = s["id"] | 0;
    setor.nome = s["nome"] | "";
    setor.lat = s["lat"] | 0.0;   // null (setor sem posição) vira 0
    setor.lng = s["lng"] | 0.0;
    setor.raio = s["raio"] | 0;
    Serial.printf("  setor %d %s (%.6f, %.6f), raio %d m\n",
                  setor.id, setor.nome.c_str(), setor.lat, setor.lng, setor.raio);
    qtdSetores++;
  }
  Serial.printf("%d setores carregados\n", qtdSetores);

  // a lista pode mudar de ordem: mantém marcado o mesmo setor; se o setor aberto sumiu, volta (docs/ux.md)
  if (setorAberto && indiceDoSetor(setorAberto) < 0) voltarParaSetores();
  montarLista(marcadoAntes);
}

void carregarObras(const String& json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    Serial.println("JSON de obras inválido");
    return;
  }

  int idMarcada = obraMarcada < qtdObras ? obras[obraMarcada].id : 0;   // para manter a mesma obra marcada

  qtdObras = 0;
  for (JsonObject o : doc["obras"].as<JsonArray>()) {
    if (qtdObras >= MAX_OBRAS) break;
    Obra& obra = obras[qtdObras];
    obra.id = o["id"] | 0;
    obra.nome = o["nome"] | "";
    obra.qtdCuriosidades = 0;
    for (JsonVariant c : o["curiosidades"].as<JsonArray>()) {
      if (obra.qtdCuriosidades >= MAX_CURIOSIDADES) break;
      obra.curiosidades[obra.qtdCuriosidades] = c.as<String>();
      obra.qtdCuriosidades++;
    }
    obra.lat = o["lat"] | 0.0;
    obra.lng = o["lng"] | 0.0;
    Serial.printf("  obra %d %s (%.6f, %.6f), %d curiosidades\n",
                  obra.id, obra.nome.c_str(), obra.lat, obra.lng, obra.qtdCuriosidades);
    qtdObras++;
  }
  Serial.printf("%d obras carregadas\n", qtdObras);

  // a lista pode mudar: mantém a mesma obra marcada; se a obra aberta sumiu, volta (docs/ux.md)
  obraMarcada = 0;
  for (int i = 0; i < qtdObras; i++) {
    if (obras[i].id == idMarcada) obraMarcada = i;
  }
  if (telaAtual == TELA_OBRA && (qtdObras == 0 || obras[obraMarcada].id != idMarcada)) {
    voltarParaSetores();
  } else if (qtdObras > 0 && curiosidadeAtual >= obras[obraMarcada].qtdCuriosidades) {
    curiosidadeAtual = 0;
  }
}

void carregarDispositivos(const String& json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    Serial.println("JSON de dispositivos inválido");
    return;
  }

  String meuMac = WiFi.macAddress();   // AA:BB:CC:DD:EE:FF, o mesmo formato do site
  for (JsonObject d : doc["dispositivos"].as<JsonArray>()) {
    if (meuMac == (d["mac"] | "")) {
      meuId = d["id"] | "";
      meuNome = d["nome"] | "";
      meuGrupo = d["grupo"] | "";
      Serial.println("Sou " + meuId + ", com '" + meuNome + "' do grupo '" + meuGrupo + "'");
      return;
    }
  }
  meuId = "";
  meuNome = "";
  meuGrupo = "";
  Serial.println("Meu MAC " + meuMac + " não está cadastrado em Navegadores no site");
}


// ===== [etapa 2] mensagens e conexão =====
// shortcut: aplica a lista nova na hora; a regra de esperar ~20 s sem mexer no botão
// (docs/requisitos-tecnicos.md) fica para depois.
void recebeuMensagem(String& topico, String& conteudo) {
  Serial.println("Recebi " + topico + " (" + String(conteudo.length()) + " bytes)");

  if (topico == "museu/setores") {
    carregarSetores(conteudo);
    precisaDesenhar = true;
  } else if (topico == "museu/dispositivos") {
    carregarDispositivos(conteudo);
  } else if (topico == "tela/4") {
    JsonDocument doc;
    if (deserializeJson(doc, conteudo)) return;
    int t = doc["tela"] | 0;
    if (t == 1 || t == 2) {
      alerta = t;
      alertaNome = doc["nome"] | "";
      alertaValor = t == 1 ? (doc["distancia"] | 0) : (doc["minutos"] | 0);
      precisaDesenhar = true;
    }
  } else if (topico == "museu/posicao-teste") {
    JsonDocument doc;
    posicaoSimulada = conteudo.length() > 0 && !deserializeJson(doc, conteudo);
    if (posicaoSimulada) {
      minhaLat = doc["lat"] | 0.0;
      minhaLng = doc["lng"] | 0.0;
      Serial.printf("Posição simulada: (%.6f, %.6f)\n", minhaLat, minhaLng);
    } else {
      Serial.println("Sem posição simulada: volta a usar o Google");
    }
    montarLista(idMarcado());   // a lista de próximos muda na hora
    precisaDesenhar = true;
  } else if (setorAberto && topico == topicoObras(setorAberto)) {
    carregarObras(conteudo);
    precisaDesenhar = true;
  }
}

void conectar() {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.print("Conectando ao WiFi");
    WiFi.begin(WIFI_REDE, WIFI_SENHA);
    while (WiFi.status() != WL_CONNECTED) {
      Serial.print(".");
      delay(500);
    }
    Serial.println(" ok, MAC " + WiFi.macAddress());
  }

  Serial.print("Conectando ao MQTT");
  while (!mqtt.connected()) {
    mqtt.connect(("nav-" + WiFi.macAddress()).c_str(), MQTT_USUARIO, MQTT_SENHA);   // id único por placa
    Serial.print(".");
    delay(1000);
  }
  Serial.println(" ok");

  // as retidas chegam logo depois de assinar
  mqtt.subscribe("museu/setores");
  mqtt.subscribe("museu/dispositivos");
  mqtt.subscribe("museu/posicao-teste");
  mqtt.subscribe("tela/4");   // alertas
  setorAssinado = 0;   // sessão nova: o loop assina de novo as obras do setor aberto
}

// Chamado no loop: deixa assinadas só as obras do setor aberto.
void sincronizarAssinatura() {
  if (setorAssinado == setorAberto) return;
  if (setorAssinado) mqtt.unsubscribe(topicoObras(setorAssinado));
  if (setorAberto) mqtt.subscribe(topicoObras(setorAberto));   // a retida chega logo, em carregarObras()
  setorAssinado = setorAberto;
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


// ===== [Luis] desenhos reutilizados =====
void desenharMoldura() {
  tela.drawRect(4, 4, 288, 120, GxEPD_BLACK);
  tela.drawRect(5, 5, 286, 118, GxEPD_BLACK);
  tela.drawRect(6, 6, 284, 116, GxEPD_BLACK);
}

// Dica pequena no rodapé, dizendo o que o botão faz
void escreverDica(int x, String texto) {
  fontes.setFont( u8g2_font_helvR08_te );
  fontes.setFontMode(1);
  fontes.setCursor(x, 116);
  fontes.print(texto);
}

void desenharSetaCima(int y) {
  tela.fillTriangle(276, y, 272, y + 6, 280, y + 6, GxEPD_BLACK);
}

void desenharSetaBaixo(int y) {
  tela.fillTriangle(272, y, 280, y, 276, y + 6, GxEPD_BLACK);
}


// ===== [Luis, adaptado] menu com rolagem (Setores e Obras do setor) =====
int qtdItens() {
  if (telaAtual == TELA_MENU) return 2;
  if (telaAtual == TELA_SETORES) return qtdVisiveis;
  return qtdObras;
}

String textoItem(int i) {
  if (telaAtual == TELA_MENU) return i == 0 ? "Todos os setores" : "Setores próximos";
  if (telaAtual == TELA_SETORES) {
    int s = visiveis[i];
    if (achouProximos) return setores[s].nome + "  " + String((int) distanciaAte(s)) + " m";
    return setores[s].nome;
  }
  return obras[i].nome;
}

void desenharMenu(String titulo, int marcado) {
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();

  fontes.setFont( u8g2_font_helvB12_te );
  fontes.setFontMode(1);
  fontes.setCursor(20, 28);
  fontes.print(titulo);
  tela.drawLine(14, 36, 282, 36, GxEPD_BLACK);

  int total = qtdItens();
  if (total == 0) {
    fontes.setFont( u8g2_font_helvR08_te );
    fontes.setCursor(24, 70);
    fontes.print("Nada para mostrar aqui.");
    return;
  }

  // cabem 3 itens; a lista rola para o item marcado ficar sempre visível
  int inicio = marcado - 2;
  if (inicio < 0) {
    inicio = 0;
  }

  fontes.setFont( u8g2_font_helvB10_te );
  for (int linha = 0; linha < 3; linha++) {
    int i = inicio + linha;
    if (i < total) {
      int y = 56 + linha * 18;

      // item marcado: bolinha preta à esquerda (como na tela 4 original do Luis)
      if (i == marcado) {
        tela.fillCircle(26, y - 5, 5, GxEPD_BLACK);
      }

      fontes.setCursor(40, y);
      fontes.print(textoItem(i));
    }
  }

  // setas indicando que tem mais itens acima/abaixo
  if (inicio > 0) {
    desenharSetaCima(45);
  }
  if (inicio + 3 < total) {
    desenharSetaBaixo(88);
  }
}


// ===== [Luis, adaptado] quebra de texto em linhas, sem cortar palavras =====
const int MAX_LINHAS = 10;
const int LINHAS_POR_TELA = 5;
String linhasTexto[MAX_LINHAS];
int qtdLinhas = 0;

void adicionarLinha(String linha) {
  if (qtdLinhas < MAX_LINHAS) {
    linhasTexto[qtdLinhas] = linha;
    qtdLinhas = qtdLinhas + 1;
  }
}

void quebrarTexto(String texto) {
  fontes.setFont( u8g2_font_helvR08_te );
  qtdLinhas = 0;

  texto = texto + " ";
  String linha = "";
  String palavra = "";

  for (int i = 0; i < texto.length(); i++) {
    char c = texto[i];

    if (c == ' ' || c == '\n') {
      if (palavra.length() > 0) {
        String tentativa = palavra;
        if (linha.length() > 0) {
          tentativa = linha + " " + palavra;
        }

        // 266 px = largura útil dentro da moldura
        if (linha.length() == 0 || fontes.getUTF8Width(tentativa.c_str()) <= 266) {
          linha = tentativa;
        } else {
          adicionarLinha(linha);
          linha = palavra;
        }
        palavra = "";
      }

      if (c == '\n' && linha.length() > 0) {
        adicionarLinha(linha);
        linha = "";
      }
    } else {
      palavra = palavra + c;
    }
  }

  if (linha.length() > 0) {
    adicionarLinha(linha);
  }
}


// ===== [NOVO] as telas de navegação (docs/ux.md) =====
void telaMenu() {
  desenharMenu("Menu:", opcaoMenu);
  escreverDica(20, "Cima/baixo: escolher    Clique: entrar");
  tela.display(true);
}

// [Mapa] Setores próximos como mini mapa: as bordas da área são os extremos dos pontos (este ESP e os
// setores próximos). Quadrado = setor (preenchido = marcado), círculo vazado = este navegador.
const int MAPA_X = 26, MAPA_Y = 32, MAPA_L = 244, MAPA_A = 62;   // embaixo sobra espaço para os nomes
double mapaK, mapaMinX, mapaMaxY, mapaEscala;
int mapaOffX, mapaOffY;
int mapaX(double lng) { return mapaOffX + (int) ((lng * mapaK - mapaMinX) * mapaEscala); }
int mapaY(double lat) { return mapaOffY + (int) ((mapaMaxY - lat) * mapaEscala); }   // norte em cima

void desenharMapa() {
  mapaK = cos(radians(minhaLat));   // 1 grau de longitude encolhe longe do equador
  double minX = minhaLng * mapaK, maxX = minX, minY = minhaLat, maxY = minY;
  for (int v = 0; v < qtdVisiveis; v++) {
    Setor& s = setores[visiveis[v]];
    minX = fmin(minX, s.lng * mapaK);  maxX = fmax(maxX, s.lng * mapaK);
    minY = fmin(minY, s.lat);          maxY = fmax(maxY, s.lat);
  }
  const double MINIMO = 20 / 111320.0;   // 20 m em graus: pontos juntos não dividem por zero
  double larg = fmax(maxX - minX, MINIMO), alt = fmax(maxY - minY, MINIMO);
  mapaEscala = fmin(MAPA_L / larg, MAPA_A / alt);   // mesma escala nos dois eixos
  mapaMinX = minX - (larg - (maxX - minX)) / 2;     // centraliza quando o lado é o mínimo
  mapaMaxY = maxY + (alt - (maxY - minY)) / 2;
  mapaOffX = MAPA_X + (MAPA_L - larg * mapaEscala) / 2;
  mapaOffY = MAPA_Y + (MAPA_A - alt * mapaEscala) / 2;

  for (int v = 0; v < qtdVisiveis; v++) {
    Setor& s = setores[visiveis[v]];
    int x = mapaX(s.lng), y = mapaY(s.lat);
    if (v == setorMarcado) tela.fillRect(x - 4, y - 4, 9, 9, GxEPD_BLACK);
    else tela.drawRect(x - 4, y - 4, 9, 9, GxEPD_BLACK);
    // nome embaixo do quadrado, sem sair da moldura
    fontes.setFont( u8g2_font_5x7_tf );
    int w = fontes.getUTF8Width(s.nome.c_str());
    fontes.setCursor(constrain(x - w / 2, 10, 286 - w), y + 13);
    fontes.print(s.nome);
  }
  tela.drawCircle(mapaX(minhaLng), mapaY(minhaLat), 6, GxEPD_BLACK);
}

void telaSetores() {
  if (soProximos && achouProximos) {
    int s = visiveis[setorMarcado];
    tela.fillScreen(GxEPD_WHITE);
    desenharMoldura();
    fontes.setFont( u8g2_font_helvB08_te );
    fontes.setFontMode(1);
    fontes.setCursor(14, 18);
    fontes.print(setores[s].nome + "  " + String((int) distanciaAte(s)) + " m");
    tela.drawLine(10, 22, 286, 22, GxEPD_BLACK);
    desenharMapa();
    escreverDica(20, "Cima/baixo   Clique: entrar   2 cliques: menu");
    tela.display(true);
    return;
  }
  String titulo = "Setores:";
  if (soProximos) titulo = achouProximos ? "Setores próximos:" : "Nenhum perto. Todos:";
  desenharMenu(titulo, setorMarcado);
  escreverDica(20, "Cima/baixo   Clique: entrar   2 cliques: menu");
  tela.display(true);
}

void telaObras() {
  desenharMenu(setores[indiceDoSetor(setorAberto)].nome + ":", obraMarcada);
  escreverDica(20, "Cima/baixo   Clique: abrir   2 cliques: voltar");
  tela.display(true);
}

void telaObra() {   // [Luis] estilo da tela 7 (detalhes da obra)
  Obra& obra = obras[obraMarcada];

  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();

  // nome da obra em destaque
  fontes.setFont( u8g2_font_helvB12_te );
  fontes.setFontMode(1);
  fontes.setCursor(16, 26);
  fontes.print(obra.nome);
  tela.drawLine(14, 34, 282, 34, GxEPD_BLACK);

  // curiosidade atual, quebrada em linhas
  if (obra.qtdCuriosidades == 0) {
    quebrarTexto("Sem curiosidades cadastradas para esta obra.");
  } else {
    quebrarTexto(obra.curiosidades[curiosidadeAtual]);
  }

  fontes.setFont( u8g2_font_helvR08_te );
  for (int i = 0; i < LINHAS_POR_TELA && i < qtdLinhas; i++) {
    fontes.setCursor(16, 50 + i * 12);
    fontes.print(linhasTexto[i]);
  }

  // rodapé: posição da curiosidade e o que o botão faz
  String posicao = "";
  if (obra.qtdCuriosidades > 1) {
    posicao = " (" + String(curiosidadeAtual + 1) + "/" + String(obra.qtdCuriosidades) + ")";
  }
  escreverDica(16, "Cima/baixo: curiosidade" + posicao + "    2 cliques: voltar");
  tela.display(true);
}

// ===== [Luis] alertas: telas 1 e 2 do telas_wepaper_mqtt.cpp =====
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

void escreverLinha(int y, String texto) {
  fontes.setFont( u8g2_font_helvB10_te );
  fontes.setFontMode(1);
  fontes.setCursor(110, y);
  fontes.print(texto);
}

String textoDistancia(int metros) {
  if (metros >= 1000) {
    String km = String(metros / 1000.0, 1);
    km.replace(".", ",");
    return km + " km";
  }
  if (metros == 1) {
    return "1 metro";
  }
  return String(metros) + " metros";
}

String textoMinutos(int quantos) {
  if (quantos == 1) {
    return "1 minuto";
  }
  return String(quantos) + " minutos";
}

void telaAlerta() {
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeMuseu();
  if (alerta == 1) {   // evento perto
    escreverLinha(48, alertaNome);
    escreverLinha(68, "está a " + textoDistancia(alertaValor));
    escreverLinha(88, "de você.");
  } else {             // encerrando
    escreverLinha(36, alertaNome);
    escreverLinha(55, "encerra em " + textoMinutos(alertaValor));
    escreverLinha(74, "Visite enquanto");
    escreverLinha(93, "há tempo!");
  }
  escreverDica(110, "Clique: fechar");
  tela.display(true);
}

// qualquer gesto com um alerta aberto só fecha o alerta e volta para a tela de antes
bool fecharAlerta() {
  if (!alerta) return false;
  alerta = 0;
  precisaDesenhar = true;
  Serial.println("Alerta fechado");
  return true;
}

void desenharTelaAtual() {
  if (alerta) {
    telaAlerta();
    return;
  }
  if (telaAtual == TELA_MENU)    telaMenu();
  if (telaAtual == TELA_SETORES) telaSetores();
  if (telaAtual == TELA_OBRAS)   telaObras();
  if (telaAtual == TELA_OBRA)    telaObra();
}


// ===== [NOVO] o que cada gesto faz em cada tela =====
// cima/baixo: passo -1 ou +1 na lista (ou nas curiosidades), dando a volta
void mover(int passo) {
  if (fecharAlerta()) return;
  int total = 0;
  int* marcado = nullptr;
  if (telaAtual == TELA_MENU)    { total = 2;           marcado = &opcaoMenu; }
  if (telaAtual == TELA_SETORES) { total = qtdVisiveis; marcado = &setorMarcado; }
  if (telaAtual == TELA_OBRAS)   { total = qtdObras;    marcado = &obraMarcada; }
  if (telaAtual == TELA_OBRA)    { total = obras[obraMarcada].qtdCuriosidades; marcado = &curiosidadeAtual; }
  if (total == 0) return;
  *marcado = (*marcado + passo + total) % total;
  Serial.printf("%s: item %d de %d\n", passo < 0 ? "Cima" : "Baixo", *marcado + 1, total);
  precisaDesenhar = true;
}

void apertouCima(GFButton& b)  { mover(-1); }
void apertouBaixo(GFButton& b) { mover(+1); }

void cliqueSimples() {
  if (fecharAlerta()) return;
  Serial.println("Clique");

  if (telaAtual == TELA_MENU) {
    soProximos = (opcaoMenu == 1);
    if (soProximos) atualizarPosicao();
    montarLista(0);
    telaAtual = TELA_SETORES;
    precisaDesenhar = true;
  } else if (telaAtual == TELA_SETORES && qtdVisiveis > 0) {
    // entra no setor: o loop assina museu/setores/{id}/obras e as obras chegam logo
    qtdObras = 0;
    setorAberto = idMarcado();
    obraMarcada = 0;
    telaAtual = TELA_OBRAS;
    Serial.println("Entrou no setor " + setores[visiveis[setorMarcado]].nome);
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS && qtdObras > 0) {
    curiosidadeAtual = 0;
    telaAtual = TELA_OBRA;
    Serial.println("Abriu a obra " + obras[obraMarcada].nome);
    precisaDesenhar = true;
  }
  // na tela Obra o clique não faz nada
}

void cliqueDuplo() {
  if (fecharAlerta()) return;
  Serial.println("Clique duplo");

  if (telaAtual == TELA_OBRA) {
    telaAtual = TELA_OBRAS;      // volta com a mesma obra marcada
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS) {
    voltarParaSetores();         // volta com o mesmo setor marcado
  } else if (telaAtual == TELA_SETORES) {
    telaAtual = TELA_MENU;
    precisaDesenhar = true;
  }
}


// ===== [NOVO] clique simples / duplo em cima dos eventos da GFButton =====
const unsigned long JANELA_DUPLO_MS = 400;   // segundo clique dentro disso = clique duplo

unsigned long instanteUltimoClique = 0;
bool cliquePendente = false;   // um clique esperando para ver se vira duplo

void botaoSolto(GFButton& botaoDoEvento) {
  unsigned long agora = millis();
  if (cliquePendente && agora - instanteUltimoClique < JANELA_DUPLO_MS) {
    cliquePendente = false;
    cliqueDuplo();
  } else {
    cliquePendente = true;
    instanteUltimoClique = agora;
  }
}

// chamado no loop: confirma o clique simples quando não veio o segundo clique
void verificarClique() {
  if (cliquePendente && millis() - instanteUltimoClique >= JANELA_DUPLO_MS) {
    cliquePendente = false;
    cliqueSimples();
  }
}


// ===== setup e loop =====
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {}
  Serial.println("Navegador: telas passivas (etapa 2, dados pelo MQTT)");

  tela.init();
  tela.setRotation(3);
  tela.fillScreen(GxEPD_WHITE);
  tela.display(false);                       // atualização completa: limpa marcas antigas

  fontes.begin(tela);
  fontes.setForegroundColor(GxEPD_BLACK);
  fontes.setBackgroundColor(GxEPD_WHITE);    // fundo das letras branco (o padrão 0 é PRETO no ePaper)
  fontes.setFontMode(1);                     // fundo transparente por padrão

  conexaoSegura.setCACert(certificado1);
  mqtt.begin("mqtt.janks.dev.br", 8883, conexaoSegura);
  mqtt.onMessage(recebeuMensagem);
  conectar();                      // os setores chegam pelo tópico retido museu/setores

  botao.setReleaseHandler(botaoSolto);
  cima.setPressHandler(apertouCima);
  baixo.setPressHandler(apertouBaixo);

  telaAtual = TELA_MENU;           // tela inicial
  precisaDesenhar = true;
}

void loop() {
  if (!mqtt.connected()) conectar();
  mqtt.loop();
  sincronizarAssinatura();

  botao.process();
  cima.process();
  baixo.process();
  verificarClique();

  if (precisaDesenhar) {
    precisaDesenhar = false;
    desenharTelaAtual();
  }
}
