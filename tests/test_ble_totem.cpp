#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <MQTT.h>
#include <time.h>
#include <NimBLEDevice.h>
#include <NimBLEBeacon.h>

const char* UUID_TOTEM = "fda50693-a4e2-4fb1-afcf-c6eb07647825"; // UUID da aula


const char* WIFI_SSID = "";
const char* WIFI_PASSWORD  = "";
const char* GOOGLE_API_KEY = "";
const char* MQTT_USER = "";
const char* MQTT_PASSWORD  = "";


void setup() {
  Serial.begin(115200);

  while (!Serial && millis() < 3000) {}
  NimBLEDevice::init("totem");

  // 1. Monta o "cartão de visita" iBeacon (25 bytes)
  NimBLEBeacon beacon;                       // já vem com o ID de fabricante Apple (4C 00)
  beacon.setProximityUUID(NimBLEUUID(UUID_TOTEM));
  beacon.setMajor(1);                        // ex.: sala
  beacon.setMinor(1);                        // ex.: totem nº 1
  beacon.setSignalPower(-59);                // RSSI esperado a 1 m (o mesmo da fórmula)

  // 2. Coloca o cartão dentro do pacote de anúncio
  NimBLEAdvertisementData dados;
  dados.setFlags(0x06);                      // BLE puro, visível para todos
  dados.setManufacturerData((uint8_t*)&beacon.getData(), sizeof(NimBLEBeacon::BeaconData));

  // 3. Começa a gritar o pacote várias vezes por segundo
  NimBLEAdvertising* anuncio = NimBLEDevice::getAdvertising();
  anuncio->setAdvertisementData(dados);
  anuncio->start();

  Serial.println("Totem anunciando...");
}

void loop() {
  delay(1000); // nada a fazer: o rádio anuncia sozinho
  Serial.println("Totem anunciando...");
}
