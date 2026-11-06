/// TESTE DE GEOLOCALIZAÇÃO COM API DO GOOGLE

#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include "certificados.h" 
#include <MQTT.h>

MQTTClient mqtt(1000);
WiFiClientSecure conexaoSegura; 

const char* WIFI_SSID     = "";
const char* WIFI_PASSWORD = "";
const char* GOOGLE_API_KEY = "";

void reconectarMQTT() { 
  if (!mqtt.connected()) { 
    Serial.print("Conectando MQTT..."); 
    while(!mqtt.connected()) { 
      mqtt.connect("mateus-teste", "", ""); 
      Serial.print("."); 
      delay(1000); 
    } 
    Serial.println(" conectado!"); 
    
    mqtt.subscribe("topico1");                // qos = 0  
    mqtt.subscribe("topico2/+/parametro", 1); // qos = 1  
  } 
}

void reconectarWiFi() { 
  if (WiFi.status() != WL_CONNECTED) { 
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD); 
    Serial.print("Conectando ao WiFi..."); 
    while (WiFi.status() != WL_CONNECTED) { 
      Serial.print("."); 
      delay(1000); 
    } 
    Serial.print("conectado!\nEndereço IP: "); 
    Serial.println(WiFi.localIP()); 
  } 
}

void recebeuMensagem(String topico, String conteudo) { 
  Serial.println(topico + ": " + conteudo); 
}

void setup() {
  Serial.begin(115200);
  
  reconectarWiFi();
  conexaoSegura.setCACert(certificado1);

  mqtt.begin("mqtt.janks.dev.br", 8883, conexaoSegura); 
  mqtt.onMessage(recebeuMensagem); 
  mqtt.setKeepAlive(10); 
  mqtt.setWill("tópico da desconexão", "conteúdo"); 

  reconectarMQTT(); 

  String espId;
  espId = WiFi.macAddress();
  espId.replace(":", "");
  espId = "esp32-" + espId;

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

    JsonDocument registro;
    registro["esp_id"] = espId;
    registro["lat"] = lat;
    registro["lng"] = lng;
    registro["precision"] = precisao;

    String payload;
    serializeJson(registro, payload);
    mqtt.publish("b4/localizacao", payload);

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
  reconectarWiFi(); 
  reconectarMQTT(); 
  mqtt.loop();
}
