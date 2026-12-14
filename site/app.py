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


def lista_atracoes():
    return banco.consultar("SELECT id, nome FROM public.atracoes ORDER BY nome")


# ---------- painel ----------

@app.get("/")
def painel():
    localizacao = banco.consultar("""
        SELECT v.nome, s.dispositivo_id, a.nome AS atracao, p.registrado_em
        FROM sessoes s
        JOIN visitantes v ON v.id = s.visitante_id
        LEFT JOIN LATERAL (
            SELECT atracao_id, registrado_em FROM posicoes
            WHERE dispositivo_id = s.dispositivo_id
            ORDER BY registrado_em DESC LIMIT 1
        ) p ON TRUE
        LEFT JOIN public.atracoes a ON a.id = p.atracao_id
        WHERE s.fim IS NULL
        ORDER BY v.nome
    """)
    baterias = banco.consultar("SELECT id, bateria, ativo FROM dispositivos ORDER BY id")
    contagem = banco.consultar("""
        SELECT
          (SELECT count(*) FROM sessoes WHERE fim IS NULL) AS em_visita,
          (SELECT count(*) FROM dispositivos) AS navegadores,
          (SELECT count(*) FROM eventos WHERE inicio + duracao_min * interval '1 minute' >= now()) AS eventos,
          (SELECT count(*) FROM public.atracoes) AS atracoes,
          (SELECT count(*) FROM public.obra) AS obras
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
        SELECT e.id, e.titulo, e.inicio, e.duracao_min, a.nome AS atracao,
               now() BETWEEN e.inicio AND e.inicio + e.duracao_min * interval '1 minute' AS acontecendo,
               e.inicio + e.duracao_min * interval '1 minute' < now() AS passou
        FROM eventos e LEFT JOIN public.atracoes a ON a.id = e.atracao_id
        ORDER BY e.inicio
    """)
    proximos = [e for e in todos if not e["passou"]]
    passados = [e for e in reversed(todos) if e["passou"]]
    return render_template("eventos.html", proximos=proximos, passados=passados, atracoes=lista_atracoes())


@app.post("/eventos")
def cadastrar_evento():
    titulo = request.form.get("titulo", "").strip()
    atracao = request.form.get("atracao")
    inicio = request.form.get("inicio")
    duracao = request.form.get("duracao", "60")
    if not titulo:
        flash("Dê um título ao evento.", "err")
    elif not atracao or not banco.consultar("SELECT 1 FROM public.atracoes WHERE id = %s", (atracao,)):
        flash("Escolha uma atração.", "err")
    elif not inicio:
        flash("Informe data e hora.", "err")
    elif not duracao.isdigit() or int(duracao) <= 0:
        flash("A duração precisa ser maior que zero.", "err")
    else:
        banco.executar("INSERT INTO eventos (titulo, atracao_id, inicio, duracao_min) VALUES (%s, %s, %s, %s)",
                       (titulo, atracao, inicio, int(duracao)))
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


# ---------- atrações e obras (tabelas da turma: public.atracoes e public.obra) ----------
# O site só lista e adiciona linhas: as tabelas são de toda a turma, então não remove nem muda a estrutura.

def numero_ou_none(campo):
    """Campo de formulário vazio -> None; senão float (ValueError se não for número)."""
    texto = request.form.get(campo, "").strip().replace(",", ".")
    return float(texto) if texto else None


@app.get("/atracoes")
def atracoes():
    lista = banco.consultar("""
        SELECT a.id, a.nome, a.resumo, a.coordenada_x, a.coordenada_y, a.raio,
               (SELECT count(*) FROM public.obra o WHERE o.atracao = a.nome) AS obras
        FROM public.atracoes a ORDER BY a.nome
    """)
    return render_template("atracoes.html", atracoes=lista, raio_padrao=mqtt_navegador.RAIO_PADRAO)


@app.post("/atracoes")
def cadastrar_atracao():
    nome = request.form.get("nome", "").strip()
    resumo = request.form.get("resumo", "").strip() or None
    try:
        x, y, raio = numero_ou_none("x"), numero_ou_none("y"), numero_ou_none("raio")
    except ValueError:
        flash("X, Y e raio precisam ser números.", "err")
        return voltar("atracoes")
    if not nome or len(nome) > MAX_NOME:
        flash(f"Dê um nome à atração, com até {MAX_NOME} letras.", "err")
    elif (x is None) != (y is None):
        flash("Preencha X e Y da planta, ou deixe os dois vazios.", "err")
    elif raio is not None and raio <= 0:
        flash("O raio precisa ser maior que zero.", "err")
    elif banco.consultar("SELECT 1 FROM public.atracoes WHERE lower(nome) = lower(%s)", (nome,)):
        # public.obra liga a obra à atração pelo nome: dois nomes iguais misturariam as obras
        flash("Já existe uma atração com esse nome.", "err")
    else:
        # public.atracoes.id não tem sequência: usa o próximo número livre
        linhas = banco.consultar("""
            INSERT INTO public.atracoes (id, nome, resumo, coordenada_x, coordenada_y, raio)
            SELECT coalesce(max(id), 0) + 1, %s, %s, %s, %s, %s FROM public.atracoes
            RETURNING id
        """, (nome, resumo, x, y, raio))
        mqtt_navegador.publicar_setores()
        mqtt_navegador.publicar_obras(linhas[0]["id"])
        flash(f"{nome} adicionada.", "ok")
    return voltar("atracoes")


@app.get("/obras")
def obras():
    lista = banco.consultar("""
        SELECT o.id, o.titulo, o.artista, o.ano, o.curiosidades, o.coordenada_x, o.coordenada_y,
               o.atracao, a.id IS NOT NULL AS atracao_existe
        FROM public.obra o LEFT JOIN public.atracoes a ON a.nome = o.atracao
        ORDER BY o.atracao NULLS LAST, o.id
    """)
    return render_template("obras.html", obras=lista, atracoes=lista_atracoes())


@app.post("/obras")
def cadastrar_obra():
    titulo = request.form.get("titulo", "").strip()
    artista = request.form.get("artista", "").strip() or None
    ano = request.form.get("ano", "").strip() or None
    descricao = request.form.get("descricao", "").strip() or None
    curiosidades = request.form.get("curiosidades", "").strip() or None
    atracao = banco.consultar("SELECT id, nome FROM public.atracoes WHERE id = %s",
                              (request.form.get("atracao") or 0,))
    try:
        x, y = numero_ou_none("x"), numero_ou_none("y")
    except ValueError:
        flash("X e Y precisam ser números.", "err")
        return voltar("obras")
    if not titulo:
        flash("Dê um título à obra.", "err")
    elif not atracao:
        flash("Escolha uma atração.", "err")
    elif (x is None) != (y is None):
        flash("Preencha X e Y da planta, ou deixe os dois vazios.", "err")
    else:
        banco.executar("""
            INSERT INTO public.obra (titulo, artista, ano, descricao, curiosidades, atracao, coordenada_x, coordenada_y)
            VALUES (%s, %s, %s, %s, %s, %s, %s, %s)
        """, (titulo, artista, ano, descricao, curiosidades, atracao[0]["nome"], x, y))
        mqtt_navegador.publicar_obras(atracao[0]["id"])
        flash(f"{titulo} adicionada em {atracao[0]['nome']}.", "ok")
    return voltar("obras")


if __name__ == "__main__":
    mqtt_navegador.iniciar()
    # 127.0.0.1: só este computador abre o site (sem login, numa rede compartilhada); o ESP só fala com o broker MQTT
    app.run(host="127.0.0.1", port=8000)
