// TESTE: navegação passiva do navegador (etapa 2: dados do site pelo MQTT)
// Segue docs/ux.md: Setores (tela inicial) -> Obras do setor -> Obra (curiosidades).
// Os dados chegam pelos tópicos retidos do site (docs/requisitos-tecnicos.md, seção 1):
//   museu/setores             assinado ao conectar
//   museu/dispositivos        assinado ao conectar (acha este navegador pelo MAC)
//   museu/setores/{id}/obras  assinado ao entrar no setor, cancelado ao voltar
// Como são retidas, chegam logo depois do subscribe, sem pedir nada ao site.
// Para compilar: certificados.h (o mesmo do telas_wepaper_mqtt.cpp) ao lado deste arquivo
// e as senhas de WiFi e MQTT preenchidas só na sua cópia.
//
// Botão (GPIO 5):
//   clique curto  -> próximo item / próxima curiosidade
//   segurar 1 s   -> entrar no setor / abrir a obra
//   dois cliques  -> voltar uma tela

// ===== includes =====
#include <Arduino.h>
#include <GxEPD2_BW.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <GFButton.h>
#include <ArduinoJson.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <MQTT.h>
#include "certificados.h"

// ===== [Luis] tela e botão =====
GFButton botao(5);

U8G2_FOR_ADAFRUIT_GFX fontes;
GxEPD2_290_T94_V2 modeloTela(10, 14, 15, 16);
GxEPD2_BW<GxEPD2_290_T94_V2, GxEPD2_290_T94_V2::HEIGHT> tela(modeloTela);


// ===== [etapa 2] WiFi e MQTT =====
// Preencher só na sua cópia, nunca commitar.
const char* WIFI_REDE    = "";
const char* WIFI_SENHA   = "";
const char* MQTT_USUARIO = "";
const char* MQTT_SENHA   = "";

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

int telaAtual = TELA_SETORES;
int setorMarcado = 0;
int obraMarcada = 0;
int curiosidadeAtual = 0;
bool precisaDesenhar = false;

// [etapa 2] este navegador em museu/dispositivos, achado pelo MAC
// shortcut: guarda só este navegador; o ESP-NOW vai precisar da lista inteira (grupo dos vizinhos).
String meuId = "";
String meuNome = "";    // visitante com o navegador ("" = sem empréstimo)
String meuGrupo = "";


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


// ===== [NOVO] leitura do JSON que chega pelo MQTT =====
void carregarSetores(const String& json) {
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

  // a lista pode mudar de ordem: mantém marcado o setor aberto; se ele sumiu, volta (docs/ux.md)
  if (setorAberto) {
    int i = indiceDoSetor(setorAberto);
    if (i >= 0) {
      setorMarcado = i;
    } else {
      voltarParaSetores();
    }
  }
  if (setorMarcado >= qtdSetores) setorMarcado = 0;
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
  setorAssinado = 0;   // sessão nova: o loop assina de novo as obras do setor aberto
}

// Chamado no loop: deixa assinadas só as obras do setor aberto.
void sincronizarAssinatura() {
  if (setorAssinado == setorAberto) return;
  if (setorAssinado) mqtt.unsubscribe(topicoObras(setorAssinado));
  if (setorAberto) mqtt.subscribe(topicoObras(setorAberto));   // a retida chega logo, em carregarObras()
  setorAssinado = setorAberto;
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
  if (telaAtual == TELA_SETORES) return qtdSetores;
  return qtdObras;
}

String textoItem(int i) {
  if (telaAtual == TELA_SETORES) return setores[i].nome;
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


// ===== [NOVO] as três telas de navegação (docs/ux.md) =====
void telaSetores() {
  desenharMenu("Setores:", setorMarcado);
  escreverDica(20, "Clique: próximo    Segure: entrar");
  tela.display(true);
}

void telaObras() {
  desenharMenu(setores[setorMarcado].nome + ":", obraMarcada);
  escreverDica(20, "Clique: próx   Segure: abrir   2 cliques: voltar");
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
  escreverDica(16, "Clique: próxima" + posicao + "    2 cliques: voltar");
  tela.display(true);
}

void desenharTelaAtual() {
  if (telaAtual == TELA_SETORES) telaSetores();
  if (telaAtual == TELA_OBRAS)   telaObras();
  if (telaAtual == TELA_OBRA)    telaObra();
}


// ===== [NOVO] o que cada gesto faz em cada tela =====
void cliqueCurto() {
  Serial.println("Clique curto");

  if (telaAtual == TELA_SETORES && qtdSetores > 0) {
    setorMarcado = (setorMarcado + 1) % qtdSetores;
  } else if (telaAtual == TELA_OBRAS && qtdObras > 0) {
    obraMarcada = (obraMarcada + 1) % qtdObras;
  } else if (telaAtual == TELA_OBRA) {
    int total = obras[obraMarcada].qtdCuriosidades;
    if (total > 0) {
      curiosidadeAtual = (curiosidadeAtual + 1) % total;
    }
  }
  precisaDesenhar = true;
}

void cliqueLongo() {
  Serial.println("Clique longo");

  if (telaAtual == TELA_SETORES && qtdSetores > 0) {
    // entra no setor: o loop assina museu/setores/{id}/obras e as obras chegam logo
    qtdObras = 0;
    setorAberto = setores[setorMarcado].id;
    obraMarcada = 0;
    telaAtual = TELA_OBRAS;
    Serial.println("Entrou no setor " + setores[setorMarcado].nome);
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS && qtdObras > 0) {
    curiosidadeAtual = 0;
    telaAtual = TELA_OBRA;
    Serial.println("Abriu a obra " + obras[obraMarcada].nome);
    precisaDesenhar = true;
  }
  // na tela Obra o clique longo não faz nada
}

void cliqueDuplo() {
  Serial.println("Clique duplo");

  if (telaAtual == TELA_OBRA) {
    telaAtual = TELA_OBRAS;      // volta com a mesma obra marcada
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS) {
    voltarParaSetores();         // volta com o mesmo setor marcado
  }
  // na tela Setores o clique duplo não faz nada
}


// ===== [NOVO] detecção de curto / longo / duplo em cima dos eventos da GFButton =====
const unsigned long TEMPO_LONGO_MS = 1000;   // segurar mais que isso = clique longo
const unsigned long JANELA_DUPLO_MS = 400;   // segundo clique dentro disso = clique duplo

unsigned long instantePressionou = 0;
unsigned long instanteUltimoClique = 0;
bool cliquePendente = false;   // um clique curto esperando para ver se vira duplo

void botaoPressionado(GFButton& botaoDoEvento) {
  instantePressionou = millis();
}

void botaoSolto(GFButton& botaoDoEvento) {
  unsigned long agora = millis();

  if (agora - instantePressionou > TEMPO_LONGO_MS) {
    cliquePendente = false;
    cliqueLongo();
  } else if (cliquePendente && agora - instanteUltimoClique < JANELA_DUPLO_MS) {
    cliquePendente = false;
    cliqueDuplo();
  } else {
    cliquePendente = true;
    instanteUltimoClique = agora;
  }
}

// chamado no loop: confirma o clique curto quando não veio o segundo clique
void verificarCliqueCurto() {
  if (cliquePendente && millis() - instanteUltimoClique >= JANELA_DUPLO_MS) {
    cliquePendente = false;
    cliqueCurto();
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

  botao.setPressHandler(botaoPressionado);
  botao.setReleaseHandler(botaoSolto);

  telaAtual = TELA_SETORES;        // tela inicial
  precisaDesenhar = true;
}

void loop() {
  if (!mqtt.connected()) conectar();
  mqtt.loop();
  sincronizarAssinatura();

  botao.process();
  verificarCliqueCurto();

  if (precisaDesenhar) {
    precisaDesenhar = false;
    desenharTelaAtual();
  }
}
