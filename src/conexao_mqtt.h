// conexao_mqtt.h: conexão com o broker e leitura dos JSON que o site publica.
// Usa: dados.h, localizacao.h (montarLista)
//
// Tópicos retidos do site (docs/requisitos-tecnicos.md, seção 1); chegam logo depois do subscribe:
//   museu/setores             assinado ao conectar
//   museu/dispositivos        assinado ao conectar (acha este navegador e os vizinhos pelo MAC)
//   museu/setores/+/obras     assinado ao conectar: chegam as obras de todos os setores e ficam no catalogo
// Testes:
//   tela/4               {"tela": 1, "nome", "distancia"} (evento perto) ou {"tela": 2, "nome", "minutos"} (encerrando)
//   museu/posicao-teste  {"lat": .., "lng": ..} troca a posição do Google; mensagem vazia volta ao Google
// Publica:
//   museu/{id}/posicao   {"setor": 3} a cada ~2 min (0 = fora de qualquer setor); o site grava em posicoes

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

WiFiClientSecure conexaoSegura;
// shortcut: mensagem de até 4 KB (o plano pede ~4096); se um setor tiver muitas obras longas, aumente aqui.
MQTTClient mqtt(4096);


// ===== [NOVO] leitura do JSON que chega pelo MQTT =====
void carregarSetores(const String& json) {
  int marcadoAntes = idMarcado();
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
    setor.resumo = s["resumo"] | "";
    setor.lat = s["lat"] | 0.0;   // null (setor sem posição) vira 0
    setor.lng = s["lng"] | 0.0;
    setor.raio = s["raio"] | 0;
    Serial.printf("  setor %d %s (%.6f, %.6f), raio %d m\n",
                  setor.id, setor.nome.c_str(), setor.lat, setor.lng, setor.raio);
    qtdSetores++;
  }
  Serial.printf("%d setores carregados\n", qtdSetores);

  // a lista pode mudar de ordem: mantém marcado o mesmo setor; se o setor aberto sumiu, volta (docs/ux.md)
  if (setorAberto && indiceDoSetor(setorAberto) < 0) voltarParaSetores();
  montarLista(marcadoAntes);
}

// Obras de um setor (museu/setores/{id}/obras): guarda em catalogo[].
// Mensagem vazia = o site apagou o setor: fica sem obras.
void carregarObras(int idSetor, const String& json) {
  int g = acharNoCatalogo(idSetor, true);
  if (g < 0) {
    Serial.println("Sem espaço para as obras do setor " + String(idSetor) + " (aumente MAX_SETORES)");
    return;
  }
  ObrasDoSetor& destino = catalogo[g];

  JsonDocument doc;
  if (json.length() > 0 && deserializeJson(doc, json)) {
    Serial.println("JSON de obras inválido");
    return;
  }

  destino.qtd = 0;
  for (JsonObject o : doc["obras"].as<JsonArray>()) {
    if (destino.qtd >= MAX_OBRAS) break;
    Obra& obra = destino.obras[destino.qtd];
    obra.id = o["id"] | 0;
    obra.nome = o["nome"] | "";
    obra.artista = o["artista"] | "";
    obra.ano = o["ano"] | "";
    obra.descricao = o["descricao"] | "";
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
    destino.qtd++;
  }
  Serial.printf("Catálogo: %d obras do setor %d\n", destino.qtd, idSetor);

  // se é o setor aberto na tela, atualiza o que está sendo mostrado
  if (setorAberto == 0 || idSetor != setorAberto) return;
  int idMarcada = obraMarcada < qtdObrasNaTela ? obrasNaTela[obraMarcada].id : 0;   // para manter a mesma obra marcada
  copiarObrasDoSetorAberto();
  precisaDesenhar = true;

  // a lista pode mudar: mantém a mesma obra marcada; se a obra aberta sumiu, volta (docs/ux.md)
  obraMarcada = 0;
  for (int i = 0; i < qtdObrasNaTela; i++) {
    if (obrasNaTela[i].id == idMarcada) obraMarcada = i;
  }
  if (telaAtual == TELA_OBRA && (qtdObrasNaTela == 0 || obrasNaTela[obraMarcada].id != idMarcada)) {
    voltarParaSetores();
  } else if (qtdObrasNaTela > 0 && paginaObra >= qtdPaginas(obrasNaTela[obraMarcada])) {
    paginaObra = 0;
  }
}

void carregarDispositivos(const String& json) {
  JsonDocument doc;
  if (deserializeJson(doc, json)) {
    Serial.println("JSON de dispositivos inválido");
    return;
  }

  // [ESP-NOW] guarda a lista inteira (vizinhos) e acha este navegador nela
  String meuMac = WiFi.macAddress();   // AA:BB:CC:DD:EE:FF, o mesmo formato do site
  meuId = "";
  meuNome = "";
  meuGrupo = "";
  qtdDispositivos = 0;
  for (JsonObject d : doc["dispositivos"].as<JsonArray>()) {
    if (qtdDispositivos >= MAX_DISPOSITIVOS) break;
    Dispositivo& disp = dispositivos[qtdDispositivos];
    disp.mac = d["mac"] | "";
    disp.mac.toUpperCase();
    disp.id = d["id"] | "";
    disp.nome = d["nome"] | "";
    disp.grupo = d["grupo"] | "";
    Serial.println("  dispositivo " + disp.id + " " + disp.mac + " '" + disp.nome + "' grupo '" + disp.grupo + "'");
    qtdDispositivos++;

    if (disp.mac == meuMac) {
      meuId = disp.id;
      meuNome = disp.nome;
      meuGrupo = disp.grupo;
    }
  }
  Serial.printf("%d dispositivos carregados\n", qtdDispositivos);

  if (meuId != "") {
    Serial.println("Sou " + meuId + ", com '" + meuNome + "' do grupo '" + meuGrupo + "'");
  } else {
    Serial.println("Meu MAC " + meuMac + " não está cadastrado em Navegadores no site");
  }
}

// [ESP-NOW] posição do MAC em dispositivos[] (-1 = não cadastrado)
int buscarDispositivo(const String& mac) {
  for (int i = 0; i < qtdDispositivos; i++) {
    if (dispositivos[i].mac == mac) return i;
  }
  return -1;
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
  } else if (topico == "tela/4") {
    JsonDocument doc;
    if (deserializeJson(doc, conteudo)) return;
    int t = doc["tela"] | 0;
    if (t == 1 || t == 2) {
      alerta = t;
      alertaNome = doc["nome"] | "";
      alertaValor = t == 1 ? (doc["distancia"] | 0) : (doc["minutos"] | 0);
      precisaDesenhar = true;
    }
  } else if (topico == "museu/posicao-teste") {
    JsonDocument doc;
    posicaoSimulada = conteudo.length() > 0 && !deserializeJson(doc, conteudo);
    if (posicaoSimulada) {
      minhaLat = doc["lat"] | 0.0;
      minhaLng = doc["lng"] | 0.0;
      Serial.printf("Posição simulada: (%.6f, %.6f)\n", minhaLat, minhaLng);
    } else {
      Serial.println("Sem posição simulada: volta a usar o Google");
    }
    posicaoAgora = true;        // publica logo a posição nova
    montarLista(idMarcado());   // a lista de próximos muda na hora
    precisaDesenhar = true;
  } else if (topico.startsWith("museu/setores/") && topico.endsWith("/obras")) {
    // museu/setores/{id}/obras: o id está entre "museu/setores/" (14 letras) e "/obras" (6 letras)
    int idSetor = topico.substring(14, topico.length() - 6).toInt();
    carregarObras(idSetor, conteudo);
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
  mqtt.subscribe("museu/posicao-teste");
  mqtt.subscribe("museu/setores/+/obras");   // + = qualquer id: obras de todos os setores
  mqtt.subscribe("tela/4");   // alertas
}

// [Posição] diz ao site em que setor este navegador está; chamado a cada posição nova (~2 min)
void publicarPosicao() {
  if (meuId == "" || !mqtt.connected()) return;
  int setor = setorOndeEstou();
  mqtt.publish("museu/" + meuId + "/posicao", "{\"setor\": " + String(setor) + "}");
  Serial.printf("Publiquei a posição: setor %d\n", setor);
}
