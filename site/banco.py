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


def registrar_posicao(dispositivo, atracao):
    """O navegador diz em que atração está (calculada por ele, pela posição do Google e o raio da atração).
    atracao é o id de public.atracoes; 0 = fora de todas: só atualiza o último contato.
    Sem chave estrangeira para a tabela da turma, então só grava id que existe."""
    executar("UPDATE dispositivos SET ultimo_contato = now() WHERE id = %s", (dispositivo,))
    if atracao:
        executar("""
            INSERT INTO posicoes (dispositivo_id, atracao_id)
            SELECT %s, id FROM public.atracoes WHERE id = %s
        """, (dispositivo, atracao))
