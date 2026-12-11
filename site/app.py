import re
from datetime import datetime
from zoneinfo import ZoneInfo

import psycopg2.errors
from flask import Flask, flash, redirect, render_template, request, url_for

import banco
import config
import mqtt_navegador

app = Flask(__name__)
app.secret_key = config.CHAVE_SECRETA

FUSO = ZoneInfo("America/Sao_Paulo")
FORMATO_MAC = re.compile(r"^([0-9A-F]{2}:){5}[0-9A-F]{2}$")
FORMATO_UUID = re.compile(r"^[0-9a-f]{8}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{4}-[0-9a-f]{12}$")
IDIOMAS = {"pt": "Português", "en": "English", "es": "Español"}
BATERIA_BAIXA = 30
MAX_NOME = 12  # o ePaper não quebra linha (docs/requisitos-tecnicos.md)


# ---------- formatação usada nas páginas ----------

@app.template_filter("hora")
def hora(valor):
    return valor.astimezone(FUSO).strftime("%H:%M") if valor else "—"


@app.template_filter("data")
def data(valor):
    return valor.strftime("%d/%m/%Y") if valor else "—"


@app.template_filter("ha_quanto")
def ha_quanto(valor):
    if not valor:
        return "—"
    minutos = int((datetime.now(FUSO) - valor).total_seconds() // 60)
    if minutos < 1:
        return "agora"
    if minutos < 60:
        return f"há {minutos} min"
    if minutos < 1440:
        return f"há {minutos // 60} h"
    return f"há {minutos // 1440} dias"


@app.template_filter("cor_bateria")
def cor_bateria(bateria):
    if bateria is None:
        return ""
    if bateria >= 75:
        return "s-ok"
    if bateria >= BATERIA_BAIXA:
        return "s-warn"
    return "s-bad"


@app.context_processor
def variaveis_globais():
    return {"IDIOMAS": IDIOMAS, "pagina": request.endpoint}


def voltar(pagina):
    # Igual ao servidor.sendHeader("Location", ...) + send(303) das práticas
    return redirect(url_for(pagina), code=303)


def lista_setores():
    return banco.consultar("SELECT id, nome FROM setores ORDER BY nome")


# ---------- painel ----------

@app.get("/")
def painel():
    localizacao = banco.consultar("""
        SELECT v.nome, s.dispositivo_id, st.nome AS setor, p.registrado_em
        FROM sessoes s
        JOIN visitantes v ON v.id = s.visitante_id
        LEFT JOIN LATERAL (
            SELECT setor_id, registrado_em FROM posicoes
            WHERE dispositivo_id = s.dispositivo_id
            ORDER BY registrado_em DESC LIMIT 1
        ) p ON TRUE
        LEFT JOIN setores st ON st.id = p.setor_id
        WHERE s.fim IS NULL
        ORDER BY v.nome
    """)
    baterias = banco.consultar("SELECT id, bateria, ativo FROM dispositivos ORDER BY id")
    contagem = banco.consultar("""
        SELECT
          (SELECT count(*) FROM sessoes WHERE fim IS NULL) AS em_visita,
          (SELECT count(*) FROM dispositivos) AS navegadores,
          (SELECT count(*) FROM eventos WHERE inicio + duracao_min * interval '1 minute' >= now()) AS eventos,
          (SELECT count(*) FROM setores) AS setores,
          (SELECT count(*) FROM beacons) AS beacons
    """)[0]
    return render_template("painel.html", localizacao=localizacao, baterias=baterias, contagem=contagem)


# ---------- recepção ----------

def navegadores_livres():
    return banco.consultar("""
        SELECT d.id, d.bateria FROM dispositivos d
        WHERE d.ativo
          AND (d.bateria IS NULL OR d.bateria >= %s)
          AND NOT EXISTS (SELECT 1 FROM sessoes s WHERE s.dispositivo_id = d.id AND s.fim IS NULL)
        ORDER BY d.bateria DESC NULLS LAST, d.id
    """, (BATERIA_BAIXA,))


@app.get("/recepcao")
def recepcao():
    em_visita = banco.consultar("""
        SELECT s.id, s.dispositivo_id, s.inicio, v.nome, v.idioma, v.grupo
        FROM sessoes s JOIN visitantes v ON v.id = s.visitante_id
        WHERE s.fim IS NULL ORDER BY s.inicio DESC
    """)
    devolvidos = banco.consultar("""
        SELECT s.dispositivo_id, s.inicio, s.fim, v.nome
        FROM sessoes s JOIN visitantes v ON v.id = s.visitante_id
        WHERE s.fim >= CURRENT_DATE ORDER BY s.fim DESC
    """)
    grupos = sorted({linha["grupo"] for linha in em_visita if linha["grupo"]})
    return render_template("recepcao.html", livres=navegadores_livres(), em_visita=em_visita,
                           devolvidos=devolvidos, grupos=grupos)


@app.post("/recepcao")
def entregar_navegador():
    nome = request.form.get("nome", "").strip()
    idioma = request.form.get("idioma", "pt")
    grupo = request.form.get("grupo", "").strip() or None
    dispositivo = request.form.get("dispositivo", "")
    if not nome or len(nome) > MAX_NOME:
        flash(f"Escreva o nome do visitante, com até {MAX_NOME} letras.", "err")
        return voltar("recepcao")
    if not dispositivo:
        flash("Não há navegador livre. Receba um de volta ou tire um da manutenção.", "err")
        return voltar("recepcao")

    conexao = banco.conectar()
    try:
        with conexao:
            with conexao.cursor() as cursor:
                cursor.execute("INSERT INTO visitantes (nome, idioma, grupo) VALUES (%s, %s, %s) RETURNING id",
                               (nome, idioma, grupo))
                visitante_id = cursor.fetchone()[0]
                cursor.execute("INSERT INTO sessoes (visitante_id, dispositivo_id) VALUES (%s, %s)",
                               (visitante_id, dispositivo))
    except psycopg2.errors.UniqueViolation:
        flash(f"{dispositivo} já está com outro visitante.", "err")
        return voltar("recepcao")
    finally:
        conexao.close()

    mqtt_navegador.publicar_dispositivos()  # os navegadores ficam sabendo quem está com quem
    flash(f"{dispositivo} entregue para {nome}.", "ok")
    return voltar("recepcao")


@app.post("/recepcao/<int:sessao_id>/devolver")
def receber_navegador(sessao_id):
    linhas = banco.consultar(
        "UPDATE sessoes SET fim = now() WHERE id = %s AND fim IS NULL RETURNING dispositivo_id",
        (sessao_id,))
    if linhas:
        dispositivo = linhas[0]["dispositivo_id"]
        mqtt_navegador.publicar_dispositivos()
        flash(f"{dispositivo} recebido de volta.", "ok")
    return voltar("recepcao")


# ---------- navegadores ----------

@app.get("/navegadores")
def navegadores():
    lista = banco.consultar("""
        SELECT d.id, d.mac, d.bateria, d.ultimo_contato, d.ativo, v.nome AS com
        FROM dispositivos d
        LEFT JOIN sessoes s ON s.dispositivo_id = d.id AND s.fim IS NULL
        LEFT JOIN visitantes v ON v.id = s.visitante_id
        ORDER BY d.id
    """)
    for d in lista:
        if not d["ativo"]:
            d["situacao"], d["classe"] = "Manutenção", "s-bad"
        elif d["com"]:
            d["situacao"], d["classe"] = "Emprestado", "s-busy"
        elif d["bateria"] is not None and d["bateria"] < BATERIA_BAIXA:
            d["situacao"], d["classe"] = "Carregar", "s-warn"
        else:
            d["situacao"], d["classe"] = "Livre", "s-ok"
    return render_template("navegadores.html", navegadores=lista)


@app.post("/navegadores")
def cadastrar_navegador():
    identificador = request.form.get("id", "").strip().upper()
    mac = request.form.get("mac", "").strip().upper() or None
    if not re.fullmatch(r"[A-Z0-9-]{2,16}", identificador):
        flash("Use só letras, números e hífen no identificador (ex.: NAV-06).", "err")
    elif mac and not FORMATO_MAC.match(mac):
        flash("MAC no formato AA:BB:CC:DD:EE:FF.", "err")
    else:
        try:
            banco.executar("INSERT INTO dispositivos (id, mac) VALUES (%s, %s)", (identificador, mac))
            mqtt_navegador.publicar_dispositivos()
            flash(f"{identificador} cadastrado.", "ok")
        except psycopg2.errors.UniqueViolation:
            flash("Já existe um navegador com esse identificador ou MAC.", "err")
    return voltar("navegadores")


@app.post("/navegadores/<identificador>/manutencao")
def alternar_manutencao(identificador):
    banco.executar("""
        UPDATE dispositivos SET ativo = NOT ativo
        WHERE id = %s AND NOT EXISTS (SELECT 1 FROM sessoes WHERE dispositivo_id = %s AND fim IS NULL)
    """, (identificador, identificador))
    return voltar("navegadores")


@app.post("/navegadores/<identificador>/remover")
def remover_navegador(identificador):
    try:
        banco.executar("DELETE FROM dispositivos WHERE id = %s", (identificador,))
        mqtt_navegador.publicar_dispositivos()
        flash(f"{identificador} removido.", "ok")
    except psycopg2.errors.ForeignKeyViolation:
        flash(f"{identificador} já foi emprestado antes; coloque em manutenção em vez de remover.", "err")
    return voltar("navegadores")


# ---------- eventos ----------

@app.get("/eventos")
def eventos():
    todos = banco.consultar("""
        SELECT e.id, e.titulo, e.inicio, e.duracao_min, st.nome AS setor,
               now() BETWEEN e.inicio AND e.inicio + e.duracao_min * interval '1 minute' AS acontecendo,
               e.inicio + e.duracao_min * interval '1 minute' < now() AS passou
        FROM eventos e LEFT JOIN setores st ON st.id = e.setor_id
        ORDER BY e.inicio
    """)
    proximos = [e for e in todos if not e["passou"]]
    passados = [e for e in reversed(todos) if e["passou"]]
    return render_template("eventos.html", proximos=proximos, passados=passados, setores=lista_setores())


@app.post("/eventos")
def cadastrar_evento():
    titulo = request.form.get("titulo", "").strip()
    setor = request.form.get("setor")
    inicio = request.form.get("inicio")
    duracao = request.form.get("duracao", "60")
    if not titulo:
        flash("Dê um título ao evento.", "err")
    elif not setor:
        flash("Cadastre um setor primeiro.", "err")
    elif not inicio:
        flash("Informe data e hora.", "err")
    elif not duracao.isdigit() or int(duracao) <= 0:
        flash("A duração precisa ser maior que zero.", "err")
    else:
        banco.executar("INSERT INTO eventos (titulo, setor_id, inicio, duracao_min) VALUES (%s, %s, %s, %s)",
                       (titulo, setor, inicio, int(duracao)))
        mqtt_navegador.enviar_evento_para_tela(titulo)
        if mqtt_navegador.mqtt is None:
            flash("Evento adicionado. MQTT desligado (MQTT_USUARIO vazio), nada foi enviado ao navegador.", "ok")
        else:
            flash(f"Evento adicionado e enviado ao navegador ({mqtt_navegador.TOPICO_TELA}).", "ok")
    return voltar("eventos")


@app.post("/alerta-fechamento")
def alerta_fechamento():
    minutos = request.form.get("minutos", "").strip()
    if not minutos.isdigit() or not 1 <= int(minutos) <= 120:
        flash("Informe em quantos minutos o museu fecha, de 1 a 120.", "err")
        return voltar("eventos")
    mqtt_navegador.enviar_alerta_fechamento(int(minutos))
    if mqtt_navegador.mqtt is None:
        flash("MQTT desligado (MQTT_USUARIO vazio), nada foi enviado ao navegador.", "ok")
    else:
        flash(f"Alerta enviado ao navegador: museu fecha em {int(minutos)} min ({mqtt_navegador.TOPICO_TELA}).", "ok")
    return voltar("eventos")


@app.post("/eventos/<int:evento_id>/remover")
def remover_evento(evento_id):
    banco.executar("DELETE FROM eventos WHERE id = %s", (evento_id,))
    flash("Evento removido.", "ok")
    return voltar("eventos")


# ---------- setores e beacons ----------

@app.get("/setores")
def setores():
    lista = banco.consultar("""
        SELECT st.id, st.nome, st.ala, st.x_pct, st.y_pct, st.raio,
               (SELECT count(*) FROM beacons b WHERE b.setor_id = st.id) AS beacons,
               (SELECT count(*) FROM eventos e WHERE e.setor_id = st.id)
             + (SELECT count(*) FROM obras o WHERE o.setor_id = st.id) AS usos
        FROM setores st ORDER BY st.nome
    """)
    beacons = banco.consultar("""
        SELECT b.id, b.identificador, b.tipo, b.rssi_1m, st.nome AS setor
        FROM beacons b JOIN setores st ON st.id = b.setor_id ORDER BY st.nome, b.identificador
    """)
    return render_template("setores.html", setores=lista, beacons=beacons)


@app.post("/setores")
def cadastrar_setor():
    nome = request.form.get("nome", "").strip()
    ala = request.form.get("ala", "").strip() or None
    x = request.form.get("x_pct", "").strip() or None
    y = request.form.get("y_pct", "").strip() or None
    raio = request.form.get("raio", "30").strip()
    if not nome or len(nome) > MAX_NOME:
        flash(f"Dê um nome ao setor, com até {MAX_NOME} letras.", "err")
    elif (x is None) != (y is None):
        flash("Preencha X e Y da planta, ou deixe os dois vazios.", "err")
    elif not raio.isdigit() or int(raio) <= 0:
        flash("O raio precisa ser maior que zero.", "err")
    else:
        try:
            banco.executar("INSERT INTO setores (nome, ala, x_pct, y_pct, raio) VALUES (%s, %s, %s, %s, %s)",
                           (nome, ala, x, y, int(raio)))
            mqtt_navegador.publicar_setores()
            flash(f"{nome} adicionado.", "ok")
        except psycopg2.errors.UniqueViolation:
            flash("Já existe um setor com esse nome.", "err")
    return voltar("setores")


@app.post("/setores/<int:setor_id>/remover")
def remover_setor(setor_id):
    banco.executar("DELETE FROM setores WHERE id = %s", (setor_id,))
    # os ESPs recebem as atrações oficiais (public.atracoes), não museu.setores: o id deste setor
    # não é o de uma atração, então não apaga a retida das obras aqui.
    mqtt_navegador.publicar_setores()
    flash("Setor removido.", "ok")
    return voltar("setores")


@app.post("/beacons")
def cadastrar_beacon():
    tipo = request.form.get("tipo", "ble")
    identificador = request.form.get("identificador", "").strip()
    # UUID em minúsculas, como o getProximityUUID().toString() do ESP32; BSSID em maiúsculas
    identificador = identificador.lower() if tipo == "ble" else identificador.upper()
    rssi = request.form.get("rssi", "").strip()
    setor = request.form.get("setor")
    if tipo == "ble" and not FORMATO_UUID.match(identificador):
        flash("UUID no formato fda50693-a4e2-4fb1-afcf-c6eb07647825.", "err")
    elif tipo == "wifi" and not FORMATO_MAC.match(identificador):
        flash("BSSID do roteador no formato AA:BB:CC:DD:EE:FF.", "err")
    elif not setor:
        flash("Cadastre um setor primeiro.", "err")
    elif rssi and not re.fullmatch(r"-?\d+", rssi):
        flash("O RSSI precisa ser um número, como -59.", "err")
    else:
        try:
            banco.executar("INSERT INTO beacons (identificador, setor_id, tipo, rssi_1m) VALUES (%s, %s, %s, %s)",
                           (identificador, setor, tipo, int(rssi) if rssi else None))
            flash("Beacon adicionado.", "ok")
        except psycopg2.errors.UniqueViolation:
            flash("Esse identificador já está cadastrado.", "err")
    return voltar("setores")


@app.post("/beacons/<int:beacon_id>/remover")
def remover_beacon(beacon_id):
    banco.executar("DELETE FROM beacons WHERE id = %s", (beacon_id,))
    flash("Beacon removido.", "ok")
    return voltar("setores")


# ---------- obras de cada setor ----------

@app.get("/obras")
def obras():
    lista = banco.consultar("""
        SELECT o.id, o.nome, o.curiosidades, o.x_pct, o.y_pct, st.nome AS setor
        FROM obras o JOIN setores st ON st.id = o.setor_id ORDER BY st.nome, o.id
    """)
    return render_template("obras.html", obras=lista, setores=lista_setores(),
                           escolha=mqtt_navegador.ULTIMA_ESCOLHA, topico_escolha=mqtt_navegador.TOPICO_ESCOLHA)


@app.post("/obras")
def cadastrar_obra():
    nome = request.form.get("nome", "").strip()
    setor = request.form.get("setor")
    curiosidades = [linha.strip() for linha in request.form.get("curiosidades", "").splitlines() if linha.strip()]
    x = request.form.get("x_pct", "").strip() or None
    y = request.form.get("y_pct", "").strip() or None
    if not nome or len(nome) > MAX_NOME:
        flash(f"Dê um nome à obra, com até {MAX_NOME} letras.", "err")
    elif not setor:
        flash("Cadastre um setor primeiro.", "err")
    elif (x is None) != (y is None):
        flash("Preencha X e Y da planta, ou deixe os dois vazios.", "err")
    else:
        banco.executar("INSERT INTO obras (setor_id, nome, curiosidades, x_pct, y_pct) VALUES (%s, %s, %s, %s, %s)",
                       (setor, nome, curiosidades, x, y))
        mqtt_navegador.publicar_obras(int(setor))
        flash(f"{nome} adicionada.", "ok")
    return voltar("obras")


@app.post("/obras/<int:obra_id>/remover")
def remover_obra(obra_id):
    linhas = banco.consultar("DELETE FROM obras WHERE id = %s RETURNING setor_id", (obra_id,))
    if linhas:
        mqtt_navegador.publicar_obras(linhas[0]["setor_id"])
        flash("Obra removida.", "ok")
    return voltar("obras")


if __name__ == "__main__":
    mqtt_navegador.iniciar()
    # 127.0.0.1: só este computador abre o site (sem login, numa rede compartilhada); o ESP só fala com o broker MQTT
    app.run(host="127.0.0.1", port=8000)
