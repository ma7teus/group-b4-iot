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
MQTTClient mqtt(2048);   // aumentado para caber a descrição da obra

// Ao ligar, a tela padrão é a seleção de obras (tela 4)
int telaAtual = 4;
bool precisaDesenhar = false;
bool mostrandoConectando = false;

String nome = "";
int distancia = 0;
int minutos = 0;

// Obras padrão, mostradas ao ligar até o servidor mandar outra lista
String obras[10] = {"Obra A", "Obra B", "Obra C"};
int qtdObras = 3;

// Obras perto de você, vindas dos beacons (tela 8)
String obrasPerto[10];
int distPerto[10];
int qtdPerto = 0;

// Item marcado no menu (telas 4 e 8)
int obraSelecionada = 0;
String obraConfirmada = "";

// Detalhes da obra (tela 7)
String autor = "";
String descricao = "";
String linhasDescricao[30];   // descrição já quebrada em linhas
int qtdLinhas = 0;
int paginaDescricao = 0;
int linhasPorPagina = 5;

unsigned long instantePressionou = 0;

// ==================== DESENHOS REUTILIZADOS ====================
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

// Círculo com um "check" dentro, usado na tela de escolha confirmada
void desenharIconeConfirmado() {
  for (int r = 30; r <= 32; r++) {
    tela.drawCircle(55, 60, r, GxEPD_BLACK);
  }
  for (int i = -2; i <= 2; i++) {
    tela.drawLine(40, 60 + i, 51, 71 + i, GxEPD_BLACK);
    tela.drawLine(51, 71 + i, 71, 49 + i, GxEPD_BLACK);
  }
}

// Texto principal, à direita do ícone
void escreverLinha(int y, String texto) {
  fontes.setFont( u8g2_font_helvB10_te );
  fontes.setFontMode(1);
  fontes.setCursor(110, y);
  fontes.print(texto);
}

// Dica pequena no rodapé, dizendo o que o botão faz
void escreverDica(int x, String texto) {
  fontes.setFont( u8g2_font_helvR08_te );
  fontes.setFontMode(1);
  fontes.setCursor(x, 116);
  fontes.print(texto);
}

// ==================== TEXTOS MAIS NATURAIS ====================
// 1 -> "1 metro", 300 -> "300 metros", 1250 -> "1,3 km"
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

// 1 -> "1 minuto", 30 -> "30 minutos"
String textoMinutos(int quantos) {
  if (quantos == 1) {
    return "1 minuto";
  }
  return String(quantos) + " minutos";
}

// ==================== QUEBRA DA DESCRIÇÃO ====================
// Divide a descrição em linhas que cabem na largura da tela,
// sem cortar palavras no meio.
void adicionarLinha(String linha) {
  if (qtdLinhas < 30) {
    linhasDescricao[qtdLinhas] = linha;
    qtdLinhas = qtdLinhas + 1;
  }
}

void quebrarDescricao() {
  fontes.setFont( u8g2_font_helvR08_te );
  qtdLinhas = 0;
  paginaDescricao = 0;

  String texto = descricao + " ";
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

      // quebra de linha manual (\n) no texto enviado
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

int totalPaginas() {
  int total = (qtdLinhas + linhasPorPagina - 1) / linhasPorPagina;
  if (total < 1) {
    total = 1;
  }
  return total;
}

// ==================== TELAS ====================
// Nas telas abaixo o nome fica sozinho numa linha,
// para nomes longos não passarem da borda.

void telaConectando() {
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeMuseu();
  escreverLinha(58, "Conectando...");
  escreverLinha(78, "Aguarde um instante.");
  tela.display(true);
}

void tela1() {   // Evento próximo
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeMuseu();
  escreverLinha(48, nome);
  escreverLinha(68, "está a " + textoDistancia(distancia));
  escreverLinha(88, "de você.");
  escreverDica(110, "Clique: ver obras");
  tela.display(true);
}

void tela2() {   // Evento encerrando
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeMuseu();
  escreverLinha(36, nome);
  escreverLinha(55, "encerra em " + textoMinutos(minutos));
  escreverLinha(74, "Visite enquanto");
  escreverLinha(93, "há tempo!");
  escreverDica(110, "Clique: ver obras");
  tela.display(true);
}

void tela3() {   // Dispositivo de outra pessoa
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeDispositivo();
  escreverLinha(36, "O dispositivo de");
  escreverLinha(55, nome);
  escreverLinha(74, "está a " + textoDistancia(distancia));
  escreverLinha(93, "de você!");
  escreverDica(110, "Clique: ver obras");
  tela.display(true);
}

// ==================== MENU DE OBRAS (telas 4 e 8) ====================
// Tela 4: "Obras perto de mim" + todas as obras da lista
// Tela 8: obras perto de você (com distância) + "Ver todas as obras"
int qtdItens() {
  if (telaAtual == 8) {
    return qtdPerto + 1;
  }
  return qtdObras + 1;
}

String textoItem(int i) {
  if (telaAtual == 8) {
    if (i < qtdPerto) {
      return obrasPerto[i];
    }
    return "Ver todas as obras";
  }
  if (i == 0) {
    return "Obras perto de mim";
  }
  return obras[i - 1];
}

String distanciaItem(int i) {
  if (telaAtual == 8 && i < qtdPerto) {
    return textoDistancia(distPerto[i]);
  }
  return "";
}

void desenharSetaCima(int y) {
  tela.fillTriangle(276, y, 272, y + 6, 280, y + 6, GxEPD_BLACK);
}

void desenharSetaBaixo(int y) {
  tela.fillTriangle(272, y, 280, y, 276, y + 6, GxEPD_BLACK);
}

void desenharMenu(String titulo) {
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();

  fontes.setFont( u8g2_font_helvB12_te );
  fontes.setFontMode(1);
  fontes.setCursor(20, 28);
  fontes.print(titulo);
  tela.drawLine(14, 36, 282, 36, GxEPD_BLACK);

  int total = qtdItens();
  if (obraSelecionada >= total) {
    obraSelecionada = 0;
  }

  // cabem 3 itens; a lista rola para o item marcado ficar sempre visível
  int inicio = obraSelecionada - 2;
  if (inicio < 0) {
    inicio = 0;
  }

  fontes.setFont( u8g2_font_helvB10_te );
  for (int linha = 0; linha < 3; linha++) {
    int i = inicio + linha;
    if (i < total) {
      int y = 56 + linha * 18;
      String texto = textoItem(i);
      String dist = distanciaItem(i);

      if (i == obraSelecionada) {
        // item marcado: faixa preta com texto branco
        tela.fillRect(14, y - 13, 254, 17, GxEPD_BLACK);
        fontes.setForegroundColor(GxEPD_WHITE);
        texto = "> " + texto;
      } else {
        texto = "   " + texto;
      }

      fontes.setCursor(20, y);
      fontes.print(texto);

      // distância alinhada à direita (só na tela 8)
      if (dist.length() > 0) {
        fontes.setCursor(262 - fontes.getUTF8Width(dist.c_str()), y);
        fontes.print(dist);
      }
      fontes.setForegroundColor(GxEPD_BLACK);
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

void tela4() {   // Seleção de obras (tela padrão)
  desenharMenu("Selecione a obra:");
  escreverDica(20, "Clique: próxima    Segure 1s: confirmar");
  tela.display(true);
}

void tela8() {   // Obras perto de você
  desenharMenu("Obras perto de você:");
  if (qtdPerto == 0) {
    fontes.setFont( u8g2_font_helvR08_te );
    fontes.setCursor(24, 82);
    fontes.print("Nenhuma obra por perto agora.");
  }
  escreverDica(20, "Clique: próxima    Segure 1s: confirmar");
  tela.display(true);
}

void tela9() {   // Procurando obras próximas
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeDispositivo();
  escreverLinha(48, "Procurando obras");
  escreverLinha(68, "perto de você...");
  escreverDica(110, "Clique: voltar às obras");
  tela.display(true);
}

void tela5() {   // Distância até a obra
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeObra();
  escreverLinha(48, nome);
  escreverLinha(68, "está a " + textoDistancia(distancia));
  escreverLinha(88, "de você.");
  escreverDica(110, "Clique: ver obras");
  tela.display(true);
}

void tela6() {   // Escolha confirmada
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();
  desenharIconeConfirmado();
  escreverLinha(36, "Escolha confirmada!");
  escreverLinha(55, obraConfirmada);
  escreverLinha(79, "Carregando");
  escreverLinha(96, "detalhes...");
  escreverDica(110, "Clique: voltar às obras");
  tela.display(true);
}

void tela7() {   // Detalhes da obra
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();

  // nome da obra em destaque
  fontes.setFont( u8g2_font_helvB12_te );
  fontes.setFontMode(1);
  fontes.setCursor(16, 26);
  fontes.print(nome);

  // autor logo abaixo
  fontes.setFont( u8g2_font_helvR10_te );
  fontes.setCursor(16, 42);
  fontes.print("por " + autor);

  tela.drawLine(14, 48, 282, 48, GxEPD_BLACK);

  // página atual da descrição
  fontes.setFont( u8g2_font_helvR08_te );
  int primeira = paginaDescricao * linhasPorPagina;
  for (int i = 0; i < linhasPorPagina; i++) {
    int indice = primeira + i;
    if (indice < qtdLinhas) {
      fontes.setCursor(16, 61 + i * 11);
      fontes.print(linhasDescricao[indice]);
    }
  }

  // rodapé: mostra se tem mais páginas
  if (paginaDescricao + 1 < totalPaginas()) {
    escreverDica(16, "Clique: continuar (" + String(paginaDescricao + 1) + "/" +
                     String(totalPaginas()) + ")    Segure: voltar às obras");
  } else {
    escreverDica(16, "Clique: voltar às obras");
  }
  tela.display(true);
}

void desenharTelaAtual() {
  mostrandoConectando = false;
  if (telaAtual == 1) { tela1(); }
  if (telaAtual == 2) { tela2(); }
  if (telaAtual == 3) { tela3(); }
  if (telaAtual == 4) { tela4(); }
  if (telaAtual == 5) { tela5(); }
  if (telaAtual == 6) { tela6(); }
  if (telaAtual == 7) { tela7(); }
  if (telaAtual == 8) { tela8(); }
  if (telaAtual == 9) { tela9(); }
}

// Mostra "Conectando..." uma vez só, mesmo que WiFi e MQTT caiam juntos
void mostrarConectando() {
  if (!mostrandoConectando) {
    telaConectando();
    mostrandoConectando = true;
  }
}

// ==================== CONEXÃO ====================
void reconectarWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    mostrarConectando();
    WiFi.begin("LabIoT", "4n1m4l5@))!!");
    Serial.print("Conectando ao WiFi...");
    while (WiFi.status() != WL_CONNECTED) {
      Serial.print(".");
      delay(1000);
    }
    Serial.print("conectado!\nEndereço IP: ");
    Serial.println(WiFi.localIP());
    precisaDesenhar = true;   // volta para a tela que estava
  }
}

void reconectarMQTT() {
  if (!mqtt.connected()) {
    mostrarConectando();
    Serial.print("Conectando MQTT...");
    while (!mqtt.connected()) {
      mqtt.connect("mateus-mateus", "aula", "zowmad-tavQez");
      Serial.print(".");
      delay(1000);
    }
    Serial.println(" conectado!");

    mqtt.subscribe("tela/4");
    precisaDesenhar = true;   // volta para a tela que estava
  }
}

/*
    {"tela":1, "nome":"Evento X", "distancia":300}
    {"tela":2, "nome":"Evento Y", "minutos":30}
    {"tela":3, "nome":"Fulano",   "distancia":100}
    {"tela":4, "obras":["Obra A", "Obra B", "Obra C"]}
    {"tela":5, "nome":"Obra A",   "distancia":50}
    {"tela":7, "nome":"Obra A", "autor":"Fulano", "descricao":"Texto..."}
    {"tela":8, "obras":[{"nome":"Obra B","distancia":3},{"nome":"Obra A","distancia":12}]}

  As telas 6 (escolha confirmada) e 9 (procurando obras) são desenhadas
  pelo próprio ESP.

  O ESP publica:
    escolha/4  -> {"indice":0, "obra":"Obra B", "lista":"proximas"}
    proximas/4 -> {"pedido":"obras_proximas"}

*/
void recebeuMensagem(String topico, String conteudo) {
  Serial.println(topico + ": " + conteudo);

  if (topico == "tela/4") {
    JsonDocument recebido;
    deserializeJson(recebido, conteudo);

    int novaTela = recebido["tela"];

    // tela 8: obras perto de você, vindas dos beacons
    if (novaTela == 8) {
      qtdPerto = recebido["obras"].size();
      if (qtdPerto > 10) {
        qtdPerto = 10;
      }
      for (int i = 0; i < qtdPerto; i++) {
        String obra = recebido["obras"][i]["nome"];
        obrasPerto[i] = obra;
        distPerto[i] = recebido["obras"][i]["distancia"];
      }

      // só troca de tela se estiver no menu ou esperando a lista,
      // para não interromper quem está lendo os detalhes de uma obra
      if (telaAtual == 4 || telaAtual == 8 || telaAtual == 9) {
        if (telaAtual != 8 || obraSelecionada > qtdPerto) {
          obraSelecionada = 0;
        }
        telaAtual = 8;
        precisaDesenhar = true;
      }
    }

    // ignora mensagens com número de tela inválido (ex.: JSON errado)
    if ((novaTela >= 1 && novaTela <= 5) || novaTela == 7) {
      telaAtual = novaTela;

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
        if (qtdObras > 10) {
          qtdObras = 10;
        }
        for (int i = 0; i < qtdObras; i++) {
          String obra = recebido["obras"][i];
          obras[i] = obra;
        }
        obraSelecionada = 0;
      }

      if (telaAtual == 7) {
        String nomeRecebido = recebido["nome"];
        String autorRecebido = recebido["autor"];
        String descricaoRecebida = recebido["descricao"];
        nome = nomeRecebido;
        autor = autorRecebido;
        descricao = descricaoRecebida;
        quebrarDescricao();
      }

      precisaDesenhar = true;
    }
  }
}

// ==================== BOTÃO ====================
// Telas 4 e 8: clique curto vai para o próximo item, segurar 1s confirma.
// Tela 7: clique passa a página da descrição, segurar volta às obras.
// Outras telas: clique volta para a seleção de obras.
void botaoPressionado(GFButton& botaoDoEvento) {
  Serial.println("Botão foi pressionado!");
  instantePressionou = millis();
}

// Envia a obra escolhida e mostra a tela de confirmação
void enviarEscolha(int indice, String obra, String lista) {
  JsonDocument dados;
  dados["indice"] = indice;
  dados["obra"] = obra;
  dados["lista"] = lista;   // "todas" ou "proximas"

  String textoJson;
  serializeJson(dados, textoJson);
  mqtt.publish("escolha/4", textoJson);
  Serial.println("Escolha enviada: " + textoJson);

  obraConfirmada = obra;
  telaAtual = 6;
}

// O que acontece ao segurar o botão em cima do item marcado
void confirmarItem() {
  if (telaAtual == 4) {
    if (obraSelecionada == 0) {
      // "Obras perto de mim": pede a lista ao servidor
      mqtt.publish("proximas/4", "{\"pedido\":\"obras_proximas\"}");
      Serial.println("Pedido de obras próximas enviado");
      telaAtual = 9;
    } else {
      enviarEscolha(obraSelecionada - 1, obras[obraSelecionada - 1], "todas");
    }
  } else {   // tela 8
    if (obraSelecionada < qtdPerto) {
      enviarEscolha(obraSelecionada, obrasPerto[obraSelecionada], "proximas");
    } else {
      // "Ver todas as obras"
      telaAtual = 4;
      obraSelecionada = 0;
    }
  }
}

void botaoSolto(GFButton& botaoDoEvento) {
  Serial.println("Botão foi solto!");
  unsigned long instanteAtual = millis();

  if (telaAtual == 4 || telaAtual == 8) {
    if (instanteAtual > instantePressionou + 1000) {
      confirmarItem();
    } else {
      obraSelecionada = obraSelecionada + 1;
      if (obraSelecionada >= qtdItens()) {
        obraSelecionada = 0;
      }
    }
    precisaDesenhar = true;
  } else if (telaAtual == 7) {
    // clique: próxima página da descrição (ou volta, se for a última)
    // segurar: volta direto para as obras
    if (instanteAtual > instantePressionou + 1000) {
      telaAtual = 4;
    } else if (paginaDescricao + 1 < totalPaginas()) {
      paginaDescricao = paginaDescricao + 1;
    } else {
      telaAtual = 4;
    }
    precisaDesenhar = true;
  } else {
    telaAtual = 4;
    precisaDesenhar = true;
  }
}

// ==================== SETUP / LOOP ====================
void setup() {
  Serial.begin(115200); delay(500);
  Serial.println("Telas via MQTT");

  tela.init();
  tela.setRotation(3);

  fontes.begin(tela);
  fontes.setForegroundColor(GxEPD_BLACK);

  reconectarWiFi();   // mostra "Conectando..." enquanto conecta
  conexaoSegura.setCACert(certificado1);
  mqtt.begin("mqtt.janks.dev.br", 8883, conexaoSegura);
  mqtt.onMessage(recebeuMensagem);
  mqtt.setKeepAlive(10);
  mqtt.setWill("status/4", "offline");
  reconectarMQTT();

  botao.setPressHandler(botaoPressionado);
  botao.setReleaseHandler(botaoSolto);

  // depois de conectar, abre direto na seleção de obras
  telaAtual = 4;
  precisaDesenhar = true;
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