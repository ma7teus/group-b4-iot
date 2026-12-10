// botoes.h: o que cada botão faz em cada tela (cima/baixo, um clique, dois cliques).
// Usa: dados.h, localizacao.h, telas.h (fecharAlerta)

GFButton botao(5);
GFButton cima(1);
GFButton baixo(2);


// ===== [NOVO] o que cada gesto faz em cada tela =====
// cima/baixo: passo -1 ou +1 na lista (ou nas curiosidades), dando a volta
void mover(int passo) {
  if (fecharAlerta()) return;
  int total = 0;
  int* marcado = nullptr;
  if (telaAtual == TELA_MENU)    { total = 2;           marcado = &opcaoMenu; }
  if (telaAtual == TELA_SETORES) { total = qtdVisiveis; marcado = &setorMarcado; }
  if (telaAtual == TELA_OBRAS)   { total = qtdObrasNaTela;    marcado = &obraMarcada; }
  if (telaAtual == TELA_OBRA)    { total = obrasNaTela[obraMarcada].qtdCuriosidades; marcado = &curiosidadeAtual; }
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
    // entra no setor: as obras já estão no catalogo desde a conexão
    setorAberto = idMarcado();
    copiarObrasDoSetorAberto();
    obraMarcada = 0;
    telaAtual = TELA_OBRAS;
    Serial.println("Entrou no setor " + setores[visiveis[setorMarcado]].nome);
    precisaDesenhar = true;
  } else if (telaAtual == TELA_OBRAS && qtdObrasNaTela > 0) {
    curiosidadeAtual = 0;
    telaAtual = TELA_OBRA;
    Serial.println("Abriu a obra " + obrasNaTela[obraMarcada].nome);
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
