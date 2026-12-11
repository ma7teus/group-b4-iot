// NAVEGADOR DO MUSEU (grupo B4): versão do MVP, vinda de tests/navegador_telas.cpp.
// Segue docs/ux.md: Menu (tela inicial) -> Setores -> Obras do setor -> Obra (curiosidades),
// com alertas por cima de qualquer tela (evento perto, encerrando, dispositivo perto).
//
// O código está dividido em pedaços, juntados aqui com #include, na ordem.
// Regra: cada arquivo só usa o que veio ANTES dele.
//   dados.h        estado compartilhado: setores, obras, tela atual, alerta
//   localizacao.h  posição pelo WiFi + Google, setores próximos
//   conexao_mqtt.h conexão com o broker e JSON do site
//   espnow.h       outros navegadores por perto (alerta "dispositivo perto")
//   bussola.h      GY-271: para onde o navegador aponta (seta para o setor) e calibração
//   telas.h       desenhos no ePaper
//   botoes.h       o que cada botão faz
//
// Para compilar, nesta pasta:
//   segredos.h     cópia do segredos.exemplo.h com as senhas preenchidas (fora do git)
//   certificados.h o mesmo dos testes (certificado1 do broker)
//
// Branch feat/pinagem-pcb: pinos da PCB (EasyEDA PCB_PCB_Proj-Final_2026-12-10), não do protótipo com fios.
// Tela: CS 8, DC 13, RST 9, BUSY 10, SCK 12, MOSI 11.
// Joystick deitado com a ordem dos pinos invertida (detalhes em botoes.h): COM no GPIO 17 (nível baixo).
// Botões: cima (GPIO 16) / baixo (GPIO 5) -> item ou curiosidade anterior / próxima
// Botão do meio (GPIO 6): escolhe/entra. Esquerda (GPIO 15): volta.
// Com um alerta aberto, qualquer botão fecha o alerta.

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
#include <esp_now.h>   // [ESP-NOW] proximidade entre navegadores
#include <Wire.h>      // [Bússola] I2C do GY-271
#include <Preferences.h>   // [Bússola] calibração salva na flash
#include "certificados.h"

#if !defined(ESP_ARDUINO_VERSION_MAJOR) || ESP_ARDUINO_VERSION_MAJOR < 3
#error "Este codigo precisa do core ESP32 3.x (callback do ESP-NOW com esp_now_recv_info_t)"
#endif

#include "segredos.h"
#include "dados.h"
#include "localizacao.h"
#include "conexao_mqtt.h"
#include "espnow.h"
#include "bussola.h"
#include "telas.h"
#include "botoes.h"


// ===== setup e loop =====
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {}
  Serial.println("Navegador: telas passivas (etapa 2, dados pelo MQTT)");
  prepararJoystick();                        // [PCB] GPIO17 vira o comum (GND) do joystick (na protoboard não faz nada)
  iniciarBussola();                          // [Bússola] GY-271 no I2C (pinos em bussola.h); sem ele segue sem seta

  // [PCB] o SPI padrão do S3 usa o GPIO 13 como MISO, que na placa é o DC da tela:
  // inicia o SPI sem MISO antes, e o tela.init() aproveita esse SPI já iniciado.
  SPI.begin(12, -1, 11, -1);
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
  if (USAR_ESPNOW) {
    iniciarEspNow();               // depois do WiFi: o ESP-NOW usa o canal do roteador
  }

  botao.setPressHandler(apertouMeio);
  esquerda.setPressHandler(apertouEsquerda);
  cima.setPressHandler(apertouCima);
  baixo.setPressHandler(apertouBaixo);

  telaAtual = TELA_MENU;           // tela inicial
  precisaDesenhar = true;
}

void loop() {
  if (!mqtt.connected()) conectar();
  mqtt.loop();

  botao.process();
  cima.process();
  baixo.process();
  esquerda.process();

  // [Posição] a cada ~2 min: scan em segundo plano, Google, e publica o setor para o site
  if (acompanharPosicao()) {
    publicarPosicao();
    montarLista(idMarcado());   // a lista e o mapa de próximos mudam com a posição
    if (telaAtual == TELA_SETORES) precisaDesenhar = true;
  }

  // [ESP-NOW] beacon ~6x por segundo + verifica vizinhos por perto
  if (USAR_ESPNOW) {
    static uint32_t ultimoBeacon = 0;
    static uint32_t intervaloBeacon = 150;
    if (millis() - ultimoBeacon > intervaloBeacon) {
      ultimoBeacon = millis();
      intervaloBeacon = 150 + random(0, 50);   // jitter para as placas não colidirem
      enviarBeacon();
    }
    verificarVizinhos();
  }

  // [Bússola] o visitante virou: redesenha a seta (só na tela que tem a seta, sem alerta por cima)
  if (atualizarBussola() && telaAtual == TELA_SETORES && soProximos && achouProximos && !alerta) {
    precisaDesenhar = true;
  }

  if (precisaDesenhar) {
    precisaDesenhar = false;
    desenharTelaAtual();
  }
}
