// botoes.h: o que cada botão faz em cada tela (cima/baixo, clique do meio, esquerda volta).
// Usa: dados.h, localizacao.h, bussola.h (calibração), telas.h (fecharAlerta)

// ===== [PCB] joystick 5D deitado sobre o soquete 1x8 =====
// O módulo ("AVR game 5D rocker joystick") vem com pinos de 90° na borda curta. Na PCB ele
// fica DEITADO (paralelo à placa, alavanca para a tampa), com pinos retos soldados no verso
// e se estendendo para baixo, para fora da borda da placa.
// Nessa posição a ordem dos pinos do módulo fica INVERTIDA em relação ao soquete da PCB:
//
//   soquete PCB (esq. -> dir.):  GND  GPIO4  GPIO6  GPIO7  GPIO15  GPIO5  GPIO16  GPIO17
//   pino do módulo encaixado:    RST  SET    MID    RHT    LFT     DWN    UP      COM
//
// Então o COM (lado comum das chaves) cai no GPIO17, que vira o "terra" do joystick
// (saída em nível baixo, ver prepararJoystick), e cada direção cai num GPIO diferente
// do nome da trilha na PCB. O RST do módulo cai no GND (apertar não faz nada) e o SET
// cai no GPIO4 (sem uso).
const uint8_t PINO_COMUM_JOYSTICK = 17;   // COM do módulo
// protoboard: botões soltos no 5, 1, 2, 3 (direto no GND); PCB: joystick (MID 6, UP 16, DWN 5, LFT 15)
GFButton botao(PLACA_PROTOBOARD ? 5 : 6);         // MID
GFButton cima(PLACA_PROTOBOARD ? 1 : 16);         // UP
GFButton baixo(PLACA_PROTOBOARD ? 2 : 5);         // DWN
GFButton esquerda(PLACA_PROTOBOARD ? 3 : 15);     // LFT
// direita (RHT) = GPIO7: sem uso no firmware hoje

// Chamar no começo do setup(), antes de ler os botões: o GPIO17 em nível baixo faz o papel
// do GND no lado comum das chaves; os GPIOs dos botões já têm pull-up (GFButton).
void prepararJoystick() {
  if (PLACA_PROTOBOARD) return;   // na protoboard os botões já vão direto no GND
  pinMode(PINO_COMUM_JOYSTICK, OUTPUT);
  digitalWrite(PINO_COMUM_JOYSTICK, LOW);
}


// ===== [NOVO] o que cada gesto faz em cada tela =====
// cima/baixo: passo -1 ou +1 na lista (ou nas páginas da obra), dando a volta
void mover(int passo) {
  if (fecharAlerta()) return;
  int total = 0;
  int* marcado = nullptr;
  if (telaAtual == TELA_MENU)    { total = QTD_OPCOES_MENU; marcado = &opcaoMenu; }
  if (telaAtual == TELA_SETORES) { total = qtdVisiveis; marcado = &setorMarcado; }
  if (telaAtual == TELA_OBRAS)   { total = qtdObrasNaTela;    marcado = &obraMarcada; }
  if (telaAtual == TELA_OBRA)    { total = qtdPaginas(obrasNaTela[obraMarcada]); marcado = &paginaObra; }
  if (total == 0) return;
  *marcado = (*marcado + passo + total) % total;
  Serial.printf("%s: item %d de %d\n", passo < 0 ? "Cima" : "Baixo", *marcado + 1, total);
  precisaDesenhar = true;
}

void apertouCima(GFButton& b)  { mover(-1); }
void apertouBaixo(GFButton& b) { mover(+1); }

void apertouMeio(GFButton& b) {
  if (fecharAlerta()) return;
  Serial.println("Clique");

  if (telaAtual == TELA_MENU && opcaoMenu == 2) {
    comecarCalibracao();          // [Bússola]
    telaAtual = TELA_CALIBRAR;
    precisaDesenhar = true;
  } else if (telaAtual == TELA_CALIBRAR) {
    if (estadoCal == CAL_FALHOU && chipBussola != BUSSOLA_NENHUMA) comecarCalibracao();   // tenta de novo
    else if (estadoCal == CAL_PRONTA) {
      estadoCal = CAL_PARADA;
      telaAtual = TELA_MENU;
      precisaDesenhar = true;
    }
  } else if (telaAtual == TELA_MENU) {
    soProximos = (opcaoMenu == 1);
    montarLista(0);
    telaAtual = TELA_SETORES;
    precisaDesenhar = true;
  } else if (telaAtual == TELA_SETORES && qtdVisiveis > 0) {
    // entra no setor: as obras já estão no catalogo desde a conexão
    setorAberto = idMarcado();
    copiarObrasDoSetorAberto();
    obraMarcada = 0;
    telaAtual = TELA_OBRAS;
    Serial.println("Entrou no setor " + setores[visiveis[setorMarcado]].nome);
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS && qtdObrasNaTela > 0) {
    paginaObra = 0;
    telaAtual = TELA_OBRA;
    Serial.println("Abriu a obra " + obrasNaTela[obraMarcada].nome);
    precisaDesenhar = true;
  }
  // na tela Obra o clique não faz nada
}

void apertouEsquerda(GFButton& b) {
  if (fecharAlerta()) return;
  Serial.println("Voltar");

  if (telaAtual == TELA_OBRA) {
    telaAtual = TELA_OBRAS;      // volta com a mesma obra marcada
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS) {
    voltarParaSetores();         // volta com o mesmo setor marcado
  } else if (telaAtual == TELA_SETORES) {
    telaAtual = TELA_MENU;
    precisaDesenhar = true;
  } else if (telaAtual == TELA_CALIBRAR) {
    cancelarCalibracao();        // [Bússola] se estava girando, a calibração anterior continua
    telaAtual = TELA_MENU;
    precisaDesenhar = true;
  }
}
