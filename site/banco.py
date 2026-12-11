import psycopg2
import psycopg2.extras

import config


def conectar():
    conexao = psycopg2.connect(
        **config.BANCO,
        options="-c search_path=museu -c timezone=America/Sao_Paulo",
    )
    return conexao


def consultar(sql, parametros=()):
    """Roda um SELECT (ou um comando com RETURNING) e devolve uma lista de dicionários."""
    conexao = conectar()
    try:
        with conexao:
            with conexao.cursor(cursor_factory=psycopg2.extras.RealDictCursor) as cursor:
                cursor.execute(sql, parametros)
                return cursor.fetchall()
    finally:
        conexao.close()


def executar(sql, parametros=()):
    """Roda um INSERT, UPDATE ou DELETE e confirma (commit)."""
    conexao = conectar()
    try:
        with conexao:
            with conexao.cursor() as cursor:
                cursor.execute(sql, parametros)
    finally:
        conexao.close()


# ---------- usadas pelo MQTT ----------

def atualizar_status(dispositivo, bateria):
    executar(
        "UPDATE dispositivos SET bateria = %s, ultimo_contato = now() WHERE id = %s",
        (bateria, dispositivo),
    )


def registrar_posicao(dispositivo, setor):
    """O navegador diz em que setor está (calculado por ele, pela posição do Google e o raio do setor).
    setor 0 = fora de qualquer setor: só atualiza o último contato."""
    executar("UPDATE dispositivos SET ultimo_contato = now() WHERE id = %s", (dispositivo,))
    if setor:
        executar("INSERT INTO posicoes (dispositivo_id, setor_id) VALUES (%s, %s)", (dispositivo, setor))


def registrar_scan(dispositivo, leituras):
    """leituras = [{"id": "fda50693-a4e2-...", "rssi": -60}, ...]
    "id" é o UUID do beacon (BLE) ou o BSSID do roteador (WiFi).
    O setor é o do beacon cadastrado com o sinal mais forte."""
    conhecidos = {
        linha["identificador"].lower(): linha["setor_id"]
        for linha in consultar("SELECT identificador, setor_id FROM beacons")
    }
    melhor = None
    for leitura in leituras:
        identificador = str(leitura.get("id", "")).strip().lower()
        if identificador in conhecidos and (melhor is None or leitura["rssi"] > melhor["rssi"]):
            melhor = {"setor_id": conhecidos[identificador], "rssi": leitura["rssi"]}
    executar("UPDATE dispositivos SET ultimo_contato = now() WHERE id = %s", (dispositivo,))
    if melhor:
        executar(
            "INSERT INTO posicoes (dispositivo_id, setor_id) VALUES (%s, %s)",
            (dispositivo, melhor["setor_id"]),
        )
