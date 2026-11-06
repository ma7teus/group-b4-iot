#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <MQTT.h>
#include <time.h>
#include "certificados.h"

const char* WIFI_SSID = "";
const char* WIFI_PASSWORD  = "";
const char* GOOGLE_API_KEY = "";
const char* MQTT_USER = "";
const char* MQTT_PASSWORD  = "";

const unsigned long INTERVALO_MS = 30000;
unsigned long ultimaConsulta = 0;

MQTTClient mqtt(1000);
WiFiClientSecure conexaoSegura;
String espId;

void reconectarWiFi() {
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    Serial.print("Conectando ao WiFi...");
    while (WiFi.status() != WL_CONNECTED) {
      Serial.print(".");
      delay(1000);
    }
    Serial.println(" conectado!");
  }
}

void reconectarMQTT() {
  if (!mqtt.connected()) {
    Serial.print("Conectando MQTT...");
    while (!mqtt.connected()) {
      mqtt.connect(espId.c_str(), MQTT_USER, MQTT_PASSWORD);
      Serial.print(".");
      delay(1000);
    }
    Serial.println(" conectado!");
  }
}

void sincronizarHorario() {
  configTime(0, 0, "pool.ntp.org");
  while (time(nullptr) < 1700000000) {
    delay(500);
  }
}

bool montarBodyGoogle(String& body) {
  int n = WiFi.scanNetworks();
  if (n <= 0) {
    Serial.println("Nenhuma rede encontrada");
    return false;
  }

  JsonDocument envio;
  envio["considerIp"] = false;
  JsonArray redes = envio["wifiAccessPoints"].to<JsonArray>();

  for (int i = 0; i < n && i < 15; i++) {
    JsonObject rede = redes.add<JsonObject>();
    rede["macAddress"]     = WiFi.BSSIDstr(i);
    rede["signalStrength"] = WiFi.RSSI(i);
    rede["channel"]        = WiFi.channel(i);
  }
  WiFi.scanDelete();

  serializeJson(envio, body);
  return true;
}

bool consultarGoogle(const String& body, double& lat, double& lng, float& accuracy) {
  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.begin(client, String("https://www.googleapis.com/geolocation/v1/geolocate?key=") + GOOGLE_API_KEY);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(10000);
  int code = http.POST(body);
  String resposta = http.getString();
  http.end();

  Serial.printf("HTTP %d\n", code);
  if (code != 200) {
    Serial.println("Erro: " + resposta);
    return false;
  }

  JsonDocument retorno;
  if (deserializeJson(retorno, resposta)) {
    Serial.println("Resposta inválida");
    return false;
  }

  lat = retorno["location"]["lat"];
  lng = retorno["location"]["lng"];
  accuracy = retorno["accuracy"];
  return true;
}

void publicarLocalizacao(double lat, double lng, float accuracy) {
  JsonDocument registro;
  registro["ts"] = (long)time(nullptr);   // segundos desde 1970, em UTC
  registro["esp_id"] = espId;
  registro["latitude"] = lat;
  registro["longitude"] = lng;
  registro["accuracy"] = accuracy;

  String payload;
  serializeJson(registro, payload);

  reconectarMQTT();   // a consulta pode ter demorado
  bool ok = mqtt.publish("dispositivos/" + espId + "/localizacao", payload);
  Serial.println((ok ? "Publicado: " : "Falha ao publicar: ") + payload);
}

void atualizarLocalizacao() {
  Serial.printf("Heap livre: %u\n", ESP.getFreeHeap());

  String body;
  double lat, lng;
  float accuracy;

  if (montarBodyGoogle(body) && consultarGoogle(body, lat, lng, accuracy)) {
    publicarLocalizacao(lat, lng, accuracy);
  }
}

void setup() {
  Serial.begin(115200);

  reconectarWiFi();
  sincronizarHorario();

  espId = WiFi.macAddress();
  espId.replace(":", "");
  espId = "esp32-" + espId;

  conexaoSegura.setCACert(certificado1);
  mqtt.begin("mqtt.janks.dev.br", 8883, conexaoSegura);
  mqtt.setKeepAlive(60);
  reconectarMQTT();

  ultimaConsulta = millis() - INTERVALO_MS;   // faz a primeira consulta logo ao ligar
}

void loop() {
  reconectarWiFi();
  reconectarMQTT();
  mqtt.loop();

  if (millis() - ultimaConsulta >= INTERVALO_MS) {
    ultimaConsulta = millis();
    atualizarLocalizacao();
  }
}
