#include <Arduino.h>
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include "certificados.h"
#include <MQTT.h>
#include <GxEPD2_BW.h>
#include <U8g2_for_Adafruit_GFX.h>
#include <GFButton.h>
#include <ArduinoJson.h>

GFButton botao(5);

U8G2_FOR_ADAFRUIT_GFX fontes;
GxEPD2_290_T94_V2 modeloTela(10, 14, 15, 16);
GxEPD2_BW<GxEPD2_290_T94_V2, GxEPD2_290_T94_V2::HEIGHT> tela(modeloTela);

WiFiClientSecure conexaoSegura;
MQTTClient mqtt(1000);

int telaAtual = 0;
bool precisaDesenhar = false;

String nome = "";
int distancia = 0;
int minutos = 0;

String obras[3] = {"Obra A", "Obra B", "Obra C"};
int qtdObras = 3;
int obraSelecionada = 0;

unsigned long instantePressionou = 0;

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

void tela1() {   // Evento próximo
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

void desenharTelaAtual() {
  if (telaAtual == 1) { tela1(); }
  if (telaAtual == 2) { tela2(); }
  if (telaAtual == 3) { tela3(); }
  if (telaAtual == 4) { tela4(); }
  if (telaAtual == 5) { tela5(); }
}

void reconectarWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin("LabIoT", "4n1m4l5@))!!");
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
      mqtt.connect("mateus-mateus", "aula", "zowmad-tavQez");
      Serial.print(".");
      delay(1000);
    }
    Serial.println(" conectado!");

    mqtt.subscribe("tela/4");
  }
}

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

void setup() {
  Serial.begin(115200); delay(500);
  Serial.println("Telas via MQTT");

  tela.init();
  tela.setRotation(3);
  tela.fillScreen(GxEPD_WHITE);
  tela.display(true);

  fontes.begin(tela);
  fontes.setForegroundColor(GxEPD_BLACK);

  reconectarWiFi();
  conexaoSegura.setCACert(certificado1);
  mqtt.begin("mqtt.janks.dev.br", 8883, conexaoSegura);
  mqtt.onMessage(recebeuMensagem);
  mqtt.setKeepAlive(10);
  mqtt.setWill("status/4", "offline");
  reconectarMQTT();

  botao.setPressHandler(botaoPressionado);
  botao.setReleaseHandler(botaoSolto);
}

void loop() {
  botao.process();
  reconectarWiFi();
  reconectarMQTT();
  mqtt.loop();

  if (precisaDesenhar) {
    precisaDesenhar = false;
    desenharTelaAtual();
  }
}