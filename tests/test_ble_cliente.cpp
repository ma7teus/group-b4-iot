// ===== [Teoria03 – Rastreio de Beacons, Parte 1] includes e variáveis globais (+ Arduino.h adicionado) =====
#include <Arduino.h>
#include <NimBLEDevice.h>
#include <NimBLEScan.h>
#include <NimBLEBeacon.h>

NimBLEScan* scannerBluetooth;
String idDoMeuBeacon = "fda50693-a4e2-4fb1-afcf-c6eb07647825";  // UUID da aula (Projeto03)


// ===== [Teoria03 – Parte 2] RSSI → distância (igual ao slide) =====
float calcularDistancia(int potenciaSinal) {
  if (potenciaSinal == 0) {
    return -1.0;
  }
  int potenciaReferencia = -59;
  float razao = potenciaSinal * 1.0 / potenciaReferencia;
  float distancia;
  if (razao < 1.0) {
    distancia = pow(razao, 10);
  } else {
    distancia = (0.89976) * pow(razao, 7.7095) + 0.111;
  }
  return (float)(int)(distancia * 10 + 0.5) / 10.0;
}


// ===== [Teoria03 – Parte 3] callback do scan (variável corrigida conforme Resumo03) =====
class MeuRastreador : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dispositivoBluetooth) override {
    std::string dadosFabricante = dispositivoBluetooth->getManufacturerData();
    if (dadosFabricante.length() != 25) {
      return;
    }
    NimBLEBeacon oBeacon = NimBLEBeacon();
    oBeacon.setData((uint8_t*)dadosFabricante.data(), (uint8_t)dadosFabricante.length());
    String idDispositivo = oBeacon.getProximityUUID().toString().c_str();

    if (idDispositivo == idDoMeuBeacon) {
      scannerBluetooth->stop();
      int potenciaSinal = dispositivoBluetooth->getRSSI();
      float distancia = calcularDistancia(potenciaSinal);
      Serial.printf("Totem a %.1f m (RSSI %d dBm)\n", distancia, potenciaSinal);
    }
  }
};


// ===== [Teoria03 – Parte 3] setup e loop (+ Serial.begin e delay adicionados) =====
void setup() {
  Serial.begin(115200);
  while (!Serial && millis() < 3000) {}
  NimBLEDevice::init("");
  scannerBluetooth = NimBLEDevice::getScan();
  scannerBluetooth->setScanCallbacks(new MeuRastreador());
}

void loop() {
  scannerBluetooth->getResults(500, false);
  delay(1000);   // uma leitura por segundo
}
