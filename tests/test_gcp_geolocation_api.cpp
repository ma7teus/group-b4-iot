/// TESTE DE GEOLOCALIZAÇÃO COM API DO GOOGLE

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>

const char* WIFI_SSID     = "";
const char* WIFI_PASSWORD = "";
const char* GOOGLE_API_KEY = "";

void setup() {
  Serial.begin(115200);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    Serial.print(".");
  }
  Serial.println("\nConectado!");

  int n = WiFi.scanNetworks();
  Serial.printf("%d redes encontradas\n", n);

  JsonDocument envio;
  envio["considerIp"] = false;
  JsonArray redes = envio["wifiAccessPoints"].to<JsonArray>();

  for (int i = 0; i < n && i < 15; i++) {
    JsonObject rede = redes.add<JsonObject>();
    rede["macAddress"]     = WiFi.BSSIDstr(i);
    rede["signalStrength"] = WiFi.RSSI(i);
    rede["channel"]        = WiFi.channel(i);
  }

  String body;
  serializeJson(envio, body);
  Serial.println("Enviando: " + body);

  WiFiClientSecure client;
  client.setInsecure();

  HTTPClient http;
  http.begin(client, String("https://www.googleapis.com/geolocation/v1/geolocate?key=") + GOOGLE_API_KEY);
  http.addHeader("Content-Type", "application/json");
  int code = http.POST(body);
  String resposta = http.getString();
  http.end();

  Serial.printf("HTTP %d\n", code);

  JsonDocument retorno;
  deserializeJson(retorno, resposta);

  if (code == 200) {
    float lat = retorno["location"]["lat"];
    float lng = retorno["location"]["lng"];
    float precisao = retorno["accuracy"];

    Serial.printf("Latitude:  %.6f\n", lat);
    Serial.printf("Longitude: %.6f\n", lng);
    Serial.printf("Precisao:  %.0f m\n", precisao);
    Serial.printf("Mapa: https://maps.google.com/?q=%.6f,%.6f\n", lat, lng);
  } else {
    String erro = retorno["error"]["message"];
    Serial.println("Erro: " + erro);
  }
}

void loop() {
}