// telas.h: tudo que é desenhado no ePaper (menu, mapa, obra, alertas).
// Usa: dados.h, localizacao.h (distanciaAte)

U8G2_FOR_ADAFRUIT_GFX fontes;
// [PCB] pinagem da placa: CS=8, DC=13, RST=9, BUSY=10 (SCK=12, MOSI=11, ver setup)
GxEPD2_290_T94_V2 modeloTela(8, 13, 9, 10);
GxEPD2_BW<GxEPD2_290_T94_V2, GxEPD2_290_T94_V2::HEIGHT> tela(modeloTela);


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
  return qtdObrasNaTela;
}

String textoItem(int i) {
  if (telaAtual == TELA_MENU) return i == 0 ? "Todos os setores" : "Setores próximos";
  if (telaAtual == TELA_SETORES) {
    int s = visiveis[i];
    if (achouProximos) return setores[s].nome + "  " + String((int) distanciaAte(s)) + " m";
    return setores[s].nome;
  }
  return obrasNaTela[i].nome;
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
    escreverDica(20, "Cima/baixo   Clique: entrar   Esq: menu");
    tela.display(true);
    return;
  }
  String titulo = "Setores:";
  if (soProximos) titulo = achouProximos ? "Setores próximos:" : "Nenhum perto. Todos:";
  desenharMenu(titulo, setorMarcado);
  escreverDica(20, "Cima/baixo   Clique: entrar   Esq: menu");
  tela.display(true);
}

void telaObras() {
  desenharMenu(setores[indiceDoSetor(setorAberto)].nome + ":", obraMarcada);
  escreverDica(20, "Cima/baixo   Clique: abrir   Esq: voltar");
  tela.display(true);
}

void telaObra() {   // [Luis] estilo da tela 7 (detalhes da obra)
  Obra& obra = obrasNaTela[obraMarcada];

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
  escreverDica(16, "Cima/baixo: curiosidade" + posicao + "    Esq: voltar");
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

// [Luis] ícone da tela 3 (dispositivo de outra pessoa), do telas_wepaper_mqtt.cpp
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

void telaAlerta() {
  tela.fillScreen(GxEPD_WHITE);
  desenharMoldura();

  if (alerta == 3) {   // [ESP-NOW] dispositivo perto (tela 3 do Luis)
    desenharIconeDispositivo();
    escreverLinha(36, "O dispositivo de");
    escreverLinha(55, alertaNome);
    escreverLinha(74, "está a " + textoDistancia(alertaValor));
    escreverLinha(93, "de você!");
    escreverDica(110, "Clique: fechar");
    tela.display(true);
    return;
  }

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
