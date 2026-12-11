import json
from datetime import datetime
from zoneinfo import ZoneInfo

import certifi
import paho.mqtt.client

import banco
import config

mqtt = None

# O ESP publica aqui a obra escolhida na tela 4 (clique longo no botão): {"indice": 0, "obra": "GabiDeusa"}
TOPICO_ESCOLHA = getattr(config, "MQTT_TOPICO_ESCOLHA", "escolha/4")
ULTIMA_ESCOLHA = None  # {"obra", "indice", "quando"}; fica só na memória e some ao reiniciar o site


# Códigos de retorno do CONNACK (MQTT 3.1.1) que o broker devolve quando recusa a conexão
MOTIVOS_RECUSA = {1: "versão do protocolo", 2: "client ID recusado", 3: "servidor indisponível",
                  4: "usuário ou senha inválidos", 5: "não autorizado"}


def on_connect(cliente, dados_usuario, flags, codigo):
    # codigo 0 = aceita. Antes o site dizia "conectado" mesmo quando o broker recusava.
    if codigo != 0:
        print(f"MQTT recusou a conexão: {MOTIVOS_RECUSA.get(codigo, '?')} (código {codigo})", flush=True)
        return
    print("MQTT conectado", flush=True)
    cliente.subscribe("museu/+/status")
    cliente.subscribe("museu/+/scan")
    cliente.subscribe("museu/+/posicao")
    cliente.subscribe(TOPICO_ESCOLHA)
    try:  # a cada conexão (e ao iniciar o site), republica o estado do museu
        publicar_tudo()
    except Exception as erro:
        print("Erro ao publicar os dados do museu: " + str(erro), flush=True)


def on_disconnect(cliente, dados_usuario, codigo):
    if codigo != 0:  # 0 = fomos nós que desconectamos
        print(f"MQTT caiu (código {codigo}); o paho tenta reconectar sozinho", flush=True)


def receber_escolha(mensagem):
    """Obra escolhida no ESP: {"indice": 0, "obra": "GabiDeusa"}."""
    global ULTIMA_ESCOLHA
    texto = mensagem.payload.decode("UTF-8", errors="replace")
    try:
        dados = json.loads(texto)
        escolha = {"obra": str(dados["obra"]), "indice": int(dados["indice"])}
    except (ValueError, KeyError, TypeError):
        print("MQTT escolha inválida em " + mensagem.topic + ": " + texto, flush=True)
        return
    escolha["quando"] = datetime.now(ZoneInfo("America/Sao_Paulo")).strftime("%H:%M:%S")
    ULTIMA_ESCOLHA = escolha
    print(f"MQTT recebeu escolha do navegador: {escolha['obra']} (posição {escolha['indice'] + 1})", flush=True)


def on_message(cliente, dados_usuario, mensagem):
    if mensagem.topic == TOPICO_ESCOLHA:
        receber_escolha(mensagem)
        return
    # tópico: museu/NAV-01/status, museu/NAV-01/scan ou museu/NAV-01/posicao
    _, dispositivo, tipo = mensagem.topic.split("/")
    texto_recebido = mensagem.payload.decode("UTF-8")
    try:
        dados = json.loads(texto_recebido)
    except ValueError:
        print("JSON inválido em " + mensagem.topic + ": " + texto_recebido)
        return
    try:
        if tipo == "status" and "bateria" in dados:
            banco.atualizar_status(dispositivo, dados["bateria"])
        elif tipo == "posicao":
            banco.registrar_posicao(dispositivo, int(dados.get("setor") or 0))
        elif tipo == "scan":
            banco.registrar_scan(dispositivo, dados.get("beacons", []))
    except Exception as erro:
        print("Erro ao gravar " + mensagem.topic + ": " + str(erro))


def iniciar():
    global mqtt
    if not config.MQTT_USUARIO:
        print("MQTT desligado (MQTT_USUARIO vazio no config.py)", flush=True)
        return
    mqtt = paho.mqtt.client.Client(client_id=config.MQTT_ID)
    mqtt.tls_set(certifi.where())
    mqtt.username_pw_set(username=config.MQTT_USUARIO, password=config.MQTT_SENHA)
    mqtt.on_connect = on_connect
    mqtt.on_disconnect = on_disconnect
    mqtt.on_message = on_message
    mqtt.connect(config.MQTT_SERVIDOR, port=config.MQTT_PORTA, keepalive=10)
    mqtt.loop_start()  # roda em segundo plano, junto com o site


def publicar(topico, dados, retida=False):
    if mqtt is None:
        print("(sem MQTT) " + topico + " " + json.dumps(dados, ensure_ascii=False), flush=True)
        return
    texto = "" if dados is None else json.dumps(dados, ensure_ascii=False)
    info = mqtt.publish(topico, payload=texto, qos=2, retain=retida)
    if info.rc == paho.mqtt.client.MQTT_ERR_SUCCESS:
        print("MQTT publicou em " + topico + " " + texto, flush=True)
    else:  # MQTT_ERR_NO_CONN: sem conexão com o broker; o paho guarda na fila e envia ao reconectar
        print(f"MQTT sem conexão (código {info.rc}), {topico} ficou na fila: {texto}", flush=True)


# ---------- teste simples: evento cadastrado -> tela do ESP ----------
# O próprio site publica o alerta no tópico que o ESP (tests/telas_wepaper_mqtt.cpp) assina.
# Esse ESP assina "tela/4" e, para {"tela": 1, "nome": "...", "distancia": N}, desenha
# "<nome> está a <N> metros de você.".
TOPICO_TELA = getattr(config, "MQTT_TOPICO_TELA", "tela/4")
DISTANCIA_TESTE = 300  # metros. Valor fixo de teste: ainda não existe distância real até o evento
MAX_NOME = 12          # o ePaper não quebra linha, então nome comprido sai da tela


def enviar_evento_para_tela(titulo):
    publicar(TOPICO_TELA, {"tela": 1, "nome": titulo[:MAX_NOME], "distancia": DISTANCIA_TESTE})


def enviar_alerta_fechamento(minutos):
    """Tela 2 do ESP: {"tela": 2, "nome": "Museu", "minutos": 30} desenha
    "Museu encerra em 30 minutos, visite enquanto há tempo!"."""
    publicar(TOPICO_TELA, {"tela": 2, "nome": "Museu", "minutos": minutos})



# ---------- dados do museu para os ESPs (docs/requisitos-tecnicos.md, seção 1) ----------
# Mensagens retidas: o broker guarda a última de cada tópico e entrega a quem assinar,
# mesmo que o ESP ligue depois. Quando algo muda, o site republica no mesmo tópico.

# Setores e obras vêm das tabelas oficiais: public.atracoes (cada atração é um "setor" no ESP)
# e public.obra (ligada à atração pelo nome, em obra.atracao).
RAIO_PADRAO = 30   # metros, para atração com raio vazio
# O ePaper mostra umas 4 a 5 linhas por página: textos maiores são cortados aqui (também mantém
# cada mensagem abaixo dos 4 KB que o ESP aceita).
MAX_TEXTO = 200


def texto_curto(texto):
    texto = " ".join((texto or "").split())   # tira quebras de linha e espaços repetidos
    if len(texto) <= MAX_TEXTO:
        return texto
    return texto[:MAX_TEXTO - 3].rsplit(" ", 1)[0] + "..."


def publicar_setores():
    """museu/setores: {"setores": [{"id", "nome", "resumo", "lat", "lng", "raio"}]}.
    lat/lng vêm da posição da atração na planta (coordenada_x, coordenada_y em %); null se não tiver."""
    setores = banco.consultar("""
        SELECT id, nome, coalesce(resumo, '') AS resumo,
               round(museu.planta_lat(coordenada_y)::numeric, 6)::float AS lat,
               round(museu.planta_lon(coordenada_x)::numeric, 6)::float AS lng,
               coalesce(raio, %s)::int AS raio
        FROM public.atracoes ORDER BY id
    """, (RAIO_PADRAO,))
    for s in setores:
        s["resumo"] = texto_curto(s["resumo"])
    publicar("museu/setores", {"setores": setores}, retida=True)


def publicar_obras(setor_id):
    """museu/setores/{id}/obras:
    {"obras": [{"id", "nome", "artista", "ano", "descricao", "lat", "lng", "curiosidades": ["..."]}]}.
    {id} é o id da atração. lat/lng vêm da posição da obra na planta; obra sem posição usa a da
    atração (com elas o ESP calcula sozinho as obras mais perto). public.obra tem as curiosidades
    num texto só: vira uma lista de 1 (vazia se não tiver)."""
    linhas = banco.consultar("""
        SELECT o.id, o.titulo, o.artista, o.ano, o.descricao, o.curiosidades,
               round(museu.planta_lat(coalesce(o.coordenada_y::numeric, a.coordenada_y))::numeric, 6)::float AS lat,
               round(museu.planta_lon(coalesce(o.coordenada_x::numeric, a.coordenada_x))::numeric, 6)::float AS lng
        FROM public.obra o
        JOIN public.atracoes a ON a.nome = o.atracao
        WHERE a.id = %s ORDER BY o.id
    """, (setor_id,))
    obras = []
    for o in linhas:
        curiosidade = texto_curto(o["curiosidades"])
        obras.append({"id": o["id"], "nome": o["titulo"],
                      "artista": (o["artista"] or "").strip(), "ano": (o["ano"] or "").strip(),
                      "descricao": texto_curto(o["descricao"]),
                      "lat": o["lat"], "lng": o["lng"],
                      "curiosidades": [curiosidade] if curiosidade else []})
    publicar(f"museu/setores/{setor_id}/obras", {"obras": obras}, retida=True)


def apagar_obras(setor_id):
    """Setor removido: mensagem vazia e retida apaga a retida do tópico."""
    publicar(f"museu/setores/{setor_id}/obras", None, retida=True)


def publicar_dispositivos():
    """museu/dispositivos: {"dispositivos": [{"mac", "id", "nome", "grupo"}]}.
    Navegador sem empréstimo ativo vai com nome e grupo vazios."""
    dispositivos = banco.consultar("""
        SELECT coalesce(d.mac::text, '') AS mac, d.id,
               coalesce(v.nome, '') AS nome, coalesce(v.grupo, '') AS grupo
        FROM dispositivos d
        LEFT JOIN sessoes s ON s.dispositivo_id = d.id AND s.fim IS NULL
        LEFT JOIN visitantes v ON v.id = s.visitante_id
        ORDER BY d.id
    """)
    publicar("museu/dispositivos", {"dispositivos": dispositivos}, retida=True)


def publicar_tudo():
    publicar_setores()
    for setor in banco.consultar("SELECT id FROM public.atracoes"):
        publicar_obras(setor["id"])
    publicar_dispositivos()
