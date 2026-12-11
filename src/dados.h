// dados.h: o estado do navegador que vários arquivos usam: setores, obras, em que tela está e o alerta aberto.
// Vem primeiro. Variável usada por um arquivo só fica nele (ex.: posição em localizacao.h).

// ===== Qual placa: muda a pinagem da tela, dos botões e da bússola de uma vez =====
// true  = protótipo na protoboard: tela CS 10, DC 14, RST 15, BUSY 16; botões meio 5, cima 1,
//         baixo 2, esquerda 3 (direto no GND); GY-271 SDA 8, SCL 9
// false = PCB: tela CS 8, DC 13, RST 9, BUSY 10; joystick no soquete (comum no 17); GY-271 SDA 41, SCL 42
// Gravar a versão errada deixa a tela em xadrez (os sinais da tela vão para os pinos errados).
const bool PLACA_PROTOBOARD = true;

// ===== [NOVO] dados carregados (variáveis globais) =====
const int MAX_SETORES = 10;
const int MAX_OBRAS = 10;
const int MAX_CURIOSIDADES = 5;

struct Setor {
  int id;
  String nome;
  String resumo;     // frase curta da atração ("Foguetes e Planetas"); "" = sem resumo
  double lat, lng;   // [etapa 2] posição do setor (0 = sem posição na planta)
  int raio;          // metros
};

struct Obra {
  int id;
  String nome;
  String artista;    // "" = sem artista
  String ano;        // texto: pode vir "1928", "séc. XV"...
  String descricao;  // "" = sem descrição
  String curiosidades[MAX_CURIOSIDADES];
  int qtdCuriosidades;
  double lat, lng;   // [etapa 2] posição da obra (ou do setor, se ela não tiver)
};

// Páginas da tela Obra (cima/baixo troca): primeiro a descrição, se tiver, depois as curiosidades.
int qtdPaginas(Obra& obra) {
  int paginas = obra.qtdCuriosidades;
  if (obra.descricao != "") paginas++;
  return paginas;
}

String textoPagina(Obra& obra, int pagina) {
  if (obra.descricao != "") {
    if (pagina == 0) return obra.descricao;
    pagina--;   // as curiosidades começam na página 1
  }
  if (pagina < obra.qtdCuriosidades) return obra.curiosidades[pagina];
  return "";
}

Setor setores[MAX_SETORES];
int qtdSetores = 0;

// catalogo: obras de TODOS os setores, como chegaram do site (museu/setores/+/obras).
// Guardadas pelo id do setor que vem no tópico: podem chegar antes do museu/setores.
struct ObrasDoSetor {
  int idSetor;
  Obra obras[MAX_OBRAS];
  int qtd;
};
ObrasDoSetor catalogo[MAX_SETORES];
int qtdCatalogo = 0;

// Obras do setor aberto, as que aparecem na tela (cópia de catalogo[])
Obra obrasNaTela[MAX_OBRAS];
int qtdObrasNaTela = 0;


// ===== [NOVO] estado da navegação =====
const int TELA_SETORES = 0;
const int TELA_OBRAS   = 1;
const int TELA_OBRA    = 2;
const int TELA_MENU    = 3;
const int TELA_CALIBRAR = 4;   // [Bússola] calibração do GY-271 (bussola.h)

int telaAtual = TELA_MENU;
int opcaoMenu = 0;       // 0 = Todos os setores, 1 = Setores próximos, 2 = Calibrar bússola
const int QTD_OPCOES_MENU = 3;
int setorMarcado = 0;    // posição em visiveis[]
int obraMarcada = 0;
int paginaObra = 0;      // página aberta na tela Obra (descrição e curiosidades)
bool precisaDesenhar = false;

// [Alertas] alerta aberto por cima da navegação
// (0 = nenhum, 1 = evento perto, 2 = encerrando, 3 = dispositivo perto)
// shortcut: um alerta novo substitui o aberto; fila e cooldown do docs/ux.md ficam para depois.
int alerta = 0;
String alertaNome = "";
int alertaValor = 0;   // metros (alertas 1 e 3) ou minutos (alerta 2)

// [Menu] setores que aparecem na tela, como índices de setores[], na ordem mostrada
// (montada por montarLista, em localizacao.h)
int visiveis[MAX_SETORES];
int qtdVisiveis = 0;

int setorAberto = 0;     // setor aberto na tela (0 = nenhum)


// ===== obras de todos os setores (catalogo) =====
// posição do setor em catalogo[]; com criar = true, abre espaço se ainda não existe (-1 = não tem / sem espaço)
int acharNoCatalogo(int idSetor, bool criar) {
  for (int g = 0; g < qtdCatalogo; g++) {
    if (catalogo[g].idSetor == idSetor) return g;
  }
  if (!criar || qtdCatalogo >= MAX_SETORES) return -1;
  catalogo[qtdCatalogo].idSetor = idSetor;
  catalogo[qtdCatalogo].qtd = 0;
  qtdCatalogo++;
  return qtdCatalogo - 1;
}

// quantas obras o setor tem no catálogo (0 se o site ainda não mandou)
int qtdObrasDoSetor(int idSetor) {
  int g = acharNoCatalogo(idSetor, false);
  if (g < 0) return 0;
  return catalogo[g].qtd;
}

// copia de catalogo[] para obrasNaTela[] as obras do setor aberto
void copiarObrasDoSetorAberto() {
  qtdObrasNaTela = 0;
  int g = acharNoCatalogo(setorAberto, false);
  if (g < 0) return;   // o site ainda não mandou obras desse setor
  for (int i = 0; i < catalogo[g].qtd; i++) {
    obrasNaTela[i] = catalogo[g].obras[i];
  }
  qtdObrasNaTela = catalogo[g].qtd;
}


// ===== [etapa 2] voltar para Setores =====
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
