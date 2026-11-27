# Copie este arquivo para config.py e preencha as senhas.
# O config.py está no .gitignore para as senhas não irem para o GitHub.

# PostgreSQL da aula (os mesmos dados do nó postgresql no Node-RED)
BANCO = {
    "host": "postgresql.janks.dev.br",
    "port": 5432,
    "dbname": "projeto_b",
    "user": "iot",
    "password": "SENHA",
    "sslmode": "require",
}

# Broker MQTT da aula. Deixe MQTT_USUARIO vazio para rodar o site sem MQTT.
MQTT_SERVIDOR = "mqtt.janks.dev.br"
MQTT_PORTA = 8883
MQTT_USUARIO = ""
MQTT_SENHA = ""
# Identificador único da conexão (como o "SEU ID" do mqtt.connect no ESP32).
# Se dois clientes usarem o mesmo ID, o broker derruba um deles.
MQTT_ID = "b4-site-museu"
# Tópico em que o site publica o evento recém-cadastrado, para o ESP de teste mostrar na tela.
# O ESP do commit 8b12796 assina "tela/4": troque o 4 pelo número da sua bancada, se for outro.
# (Opcional: sem esta linha o site usa "tela/4".)
MQTT_TOPICO_TELA = "tela/4"
# Tópico em que o ESP responde a obra escolhida na tela 4 (clique longo no botão). Também opcional.
MQTT_TOPICO_ESCOLHA = "escolha/4"

# Chave usada pelo Flask para as mensagens de confirmação (qualquer texto)
CHAVE_SECRETA = "troque-isto"
