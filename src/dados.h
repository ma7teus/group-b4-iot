// dados.h: tudo que o navegador guarda (setores, obras, dispositivos) e em que tela está.
// Vem primeiro: os outros arquivos usam estas variáveis.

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
String meuId = "";
String meuNome = "";    // visitante com o navegador ("" = sem empréstimo)
String meuGrupo = "";

// [ESP-NOW] lista inteira de museu/dispositivos, para achar nome e grupo dos vizinhos pelo MAC
const int MAX_DISPOSITIVOS = 20;
struct Dispositivo {
  String mac;     // AA:BB:CC:DD:EE:FF, o mesmo formato de WiFi.macAddress()
  String id;
  String nome;
  String grupo;
};
Dispositivo dispositivos[MAX_DISPOSITIVOS];
int qtdDispositivos = 0;

// [Alertas] alerta aberto por cima da navegação
// (0 = nenhum, 1 = evento perto, 2 = encerrando, 3 = dispositivo perto)
// shortcut: um alerta novo substitui o aberto; fila e cooldown do docs/ux.md ficam para depois.
int alerta = 0;
String alertaNome = "";
int alertaValor = 0;   // metros (alertas 1 e 3) ou minutos (alerta 2)

// [Menu] setores que aparecem na tela, como índices de setores[], na ordem mostrada
bool soProximos = false;   // escolheu "Setores próximos" no menu
bool achouProximos = false;
double minhaLat = 0, minhaLng = 0;   // posição pelo Google (0 = desconhecida)
// shortcut: posição simulada só para testar parado; vale para todos os navegadores que assinam o tópico.
bool posicaoSimulada = false;
int visiveis[MAX_SETORES];
int qtdVisiveis = 0;

int setorAberto = 0;     // setor cujas obras a tela quer (0 = nenhum)
int setorAssinado = 0;   // setor cujas obras estão assinadas no broker

String topicoObras(int idSetor) {
  return "museu/setores/" + String(idSetor) + "/obras";
}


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
