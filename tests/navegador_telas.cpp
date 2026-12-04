// TESTE: navegação passiva do navegador (etapa 1, sem WiFi e sem servidor)
// Segue docs/ux.md: Setores (tela inicial) -> Obras do setor -> Obra (curiosidades).
// Os dados vêm de mocks no MESMO formato JSON dos tópicos retidos do site
// (museu/setores e museu/setores/{id}/obras). Na etapa 2, as mensagens MQTT
// vão passar pelas mesmas funções carregarSetores() e carregarObras().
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

// ===== [Luis] tela e botão =====
GFButton botao(5);

U8G2_FOR_ADAFRUIT_GFX fontes;
GxEPD2_290_T94_V2 modeloTela(10, 14, 15, 16);
GxEPD2_BW<GxEPD2_290_T94_V2, GxEPD2_290_T94_V2::HEIGHT> tela(modeloTela);


// ===== [NOVO] mocks no formato do site (README do site, tópicos retidos) =====
// Nomes com até 12 letras: o ePaper não quebra linha.
const char* MOCK_SETORES = R"({"setores": [
  {"id": 1, "nome": "Hall", "lat": -22.9801, "lng": -43.2329, "raio": 30},
  {"id": 2, "nome": "Arte Moderna", "lat": -22.9805, "lng": -43.2335, "raio": 30},
  {"id": 3, "nome": "Ciências", "lat": -22.9810, "lng": -43.2340, "raio": 30}
]})";

const char* MOCK_OBRAS_SETOR_1 = R"({"obras": [
  {"id": 1, "nome": "Maquete", "curiosidades": [
    "Mostra o museu inteiro em miniatura: procure nela a sala onde você está agora.",
    "Cada ala tem uma cor diferente, a mesma usada nas placas dos corredores."]},
  {"id": 2, "nome": "Painel", "curiosidades": [
    "Painel com os principais acontecimentos da história do museu."]}
]})";

const char* MOCK_OBRAS_SETOR_2 = R"({"obras": [
  {"id": 3, "nome": "Abaporu", "curiosidades": [
    "Pintado por Tarsila do Amaral em 1928, como presente para Oswald de Andrade.",
    "O nome vem do tupi e significa algo como 'homem que come gente'.",
    "Inspirou o Manifesto Antropófago, marco do modernismo brasileiro."]},
  {"id": 4, "nome": "Operários", "curiosidades": [
    "Tarsila pintou o quadro em 1933, depois de uma viagem à União Soviética.",
    "Os rostos lado a lado retratam a diversidade dos trabalhadores de São Paulo."]},
  {"id": 5, "nome": "A Negra", "curiosidades": [
    "Pintada por Tarsila em 1923, em Paris, é uma das primeiras obras modernistas dela."]}
]})";

const char* MOCK_OBRAS_SETOR_3 = R"({"obras": [
  {"id": 6, "nome": "Pêndulo", "curiosidades": [
    "O pêndulo de Foucault muda de direção ao longo do dia por causa da rotação da Terra.",
    "Foi apresentado por Léon Foucault em Paris, em 1851."]},
  {"id": 7, "nome": "Prisma", "curiosidades": [
    "Um prisma de vidro separa a luz branca nas cores do arco-íris.",
    "Isaac Newton usou prismas para mostrar que a luz branca é uma mistura de cores."]}
]})";

// Na etapa 2 isto vira o subscribe em museu/setores/{id}/obras.
const char* mockObrasDoSetor(int idSetor) {
  if (idSetor == 1) return MOCK_OBRAS_SETOR_1;
  if (idSetor == 2) return MOCK_OBRAS_SETOR_2;
  if (idSetor == 3) return MOCK_OBRAS_SETOR_3;
  return R"({"obras": []})";
}


// ===== [NOVO] dados carregados (variáveis globais) =====
const int MAX_SETORES = 10;
const int MAX_OBRAS = 10;
const int MAX_CURIOSIDADES = 5;

struct Setor {
  int id;
  String nome;
};

struct Obra {
  int id;
  String nome;
  String curiosidades[MAX_CURIOSIDADES];
  int qtdCuriosidades;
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


// ===== [NOVO] leitura do JSON (mesma função para mock e, na etapa 2, para MQTT) =====
void carregarSetores(const String& json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    Serial.println("JSON de setores inválido");
    return;
  }

  qtdSetores = 0;
  for (JsonObject s : doc["setores"].as<JsonArray>()) {
    if (qtdSetores >= MAX_SETORES) break;
    setores[qtdSetores].id = s["id"] | 0;
    setores[qtdSetores].nome = s["nome"] | "";
    qtdSetores++;
  }
  Serial.printf("%d setores carregados\n", qtdSetores);
}

void carregarObras(const String& json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    Serial.println("JSON de obras inválido");
    return;
  }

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
    qtdObras++;
  }
  Serial.printf("%d obras carregadas\n", qtdObras);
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
      String texto = textoItem(i);

      if (i == marcado) {
        // item marcado: faixa preta com texto branco
        tela.fillRect(14, y - 13, 254, 17, GxEPD_BLACK);
        fontes.setForegroundColor(GxEPD_WHITE);
        texto = "> " + texto;
      } else {
        texto = "   " + texto;
      }

      fontes.setCursor(20, y);
      fontes.print(texto);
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
    // entra no setor: na etapa 2 vira o subscribe em museu/setores/{id}/obras
    carregarObras(mockObrasDoSetor(setores[setorMarcado].id));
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
    telaAtual = TELA_SETORES;    // volta com o mesmo setor marcado
    precisaDesenhar = true;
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
  Serial.println("Navegador: telas passivas (etapa 1, dados de exemplo)");

  tela.init();
  tela.setRotation(3);
  tela.fillScreen(GxEPD_WHITE);
  tela.display(false);                       // atualização completa: limpa marcas antigas

  fontes.begin(tela);
  fontes.setForegroundColor(GxEPD_BLACK);
  fontes.setBackgroundColor(GxEPD_WHITE);    // fundo das letras branco (o padrão 0 é PRETO no ePaper)
  fontes.setFontMode(1);                     // fundo transparente por padrão

  carregarSetores(MOCK_SETORES);   // na etapa 2: chega pelo tópico museu/setores

  botao.setPressHandler(botaoPressionado);
  botao.setReleaseHandler(botaoSolto);

  telaAtual = TELA_SETORES;        // tela inicial
  precisaDesenhar = true;
}

void loop() {
  botao.process();
  verificarCliqueCurto();

  if (precisaDesenhar) {
    precisaDesenhar = false;
    desenharTelaAtual();
  }
}
