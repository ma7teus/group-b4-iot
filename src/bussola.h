// bussola.h: [Bússola] GY-271 (magnetômetro) no I2C: na protoboard SDA no GPIO 8 e SCL no GPIO 9;
// na PCB (soquete MAG1) SDA no GPIO 41 e SCL no GPIO 42 (lá o 8 e o 9 são o CS e o RST da tela).
// Dá o rumo para onde o navegador aponta (o "para cima" da tela) e a direção de cada setor, para a
// seta da tela Setores próximos. Sem o sensor, ou sem calibrar, tudo funciona igual, só sem a seta.
// Vem do TesteGY271.ino: detecta o chip do mesmo jeito e usa a mesma calibração salva na flash
// (calibrar pelo teste também vale aqui). Calibrar pelo navegador: Menu -> "Calibrar bússola".
// Usa: dados.h, localizacao.h (minhaLat/minhaLng, setores)

const bool USAR_BUSSOLA = true;
// true = protótipo na protoboard (SDA 8, SCL 9); false = PCB (SDA 41, SCL 42).
// Cuidado: na PCB o 8 e o 9 são da tela; gravar a PCB com true deixa a bússola e a tela brigando.
const bool BUSSOLA_NA_PROTOBOARD = false;
const int PINO_SDA_BUSSOLA = BUSSOLA_NA_PROTOBOARD ? 8 : 41;
const int PINO_SCL_BUSSOLA = BUSSOLA_NA_PROTOBOARD ? 9 : 42;
const float DECLINACAO = -23.0;    // graus; Rio ~ -23 (negativo = oeste)
// Ângulo entre o eixo X do GY-271 e o "para cima" da tela, com a placa montada. Medir uma vez:
// aponte o topo da tela para o norte (pelo celular) e veja o "rumo" no Serial; o ajuste é 360 - rumo.
const float AJUSTE_MONTAGEM = 0;
const int DISTANCIA_SEM_SETA = 10;   // metros: mais perto que isso a posição pelo WiFi não dá direção

// limites da calibração (iguais aos do TesteGY271.ino)
const uint32_t CAL_MIN_MS = 8000;    // gira pelo menos isso
const uint32_t CAL_MAX_MS = 90000;   // e desiste depois disso
const int COBERTURA_OK = 90;         // % que cada eixo precisa atingir do maior raio
const float RAIO_MINIMO = 300;       // raio mínimo (leitura crua) para aceitar
const int LIMITE_IMA = 4000;         // leitura acima disso = ímã perto, ignora
const float TOLERANCIA_CAMPO = 0.20; // campo fora de +-20% do calibrado = interferência, ignora

enum ChipBussola { BUSSOLA_NENHUMA, BUSSOLA_QMC5883L, BUSSOLA_QMC5883P, BUSSOLA_HMC5883L };
ChipBussola chipBussola = BUSSOLA_NENHUMA;

// calibração: offset (hard iron) e escala por eixo (soft iron simples)
float calOffX = 0, calOffY = 0, calOffZ = 0;
float calEscX = 1, calEscY = 1, calEscZ = 1;
float calRaio = 0;              // tamanho do campo da Terra medido na calibração
bool bussolaCalibrada = false;
bool inverter180 = false;       // rumo + 180 (sensor montado ao contrário), do TesteGY271.ino
bool espelhar = false;          // inverte o eixo Y (L e O trocados), do TesteGY271.ino

float rumo = 0;                 // rumo verdadeiro para onde a tela aponta (0 = norte, 90 = leste)
bool temRumo = false;
float senoMedio = 0, cossenoMedio = 0;   // média do rumo (média de ângulo não pode ser direta)

// calibração pelo navegador (tela TELA_CALIBRAR)
const int CAL_PARADA = 0, CAL_GIRANDO = 1, CAL_PRONTA = 2, CAL_FALHOU = 3;
int estadoCal = CAL_PARADA;
uint32_t inicioCal = 0;
int16_t calMin[3], calMax[3];
int pctCal[3] = {0, 0, 0};      // quanto cada eixo (X, Y, Z) já girou, em % do maior

Preferences prefsBussola;


// ===== I2C =====
bool bussolaExiste(uint8_t a) { Wire.beginTransmission(a); return Wire.endTransmission() == 0; }

void bussolaEscreve(uint8_t a, uint8_t reg, uint8_t v) {
  Wire.beginTransmission(a); Wire.write(reg); Wire.write(v); Wire.endTransmission();
}

int bussolaLeRegistro(uint8_t a, uint8_t reg) {
  Wire.beginTransmission(a); Wire.write(reg);
  if (Wire.endTransmission(false) != 0) return -1;
  if (Wire.requestFrom(a, (uint8_t) 1) != 1) return -1;
  return Wire.read();
}

bool bussolaLeBytes(uint8_t a, uint8_t reg, uint8_t* b, uint8_t n) {
  // tenta com repeated start; se o chip não aceitar, tenta com STOP no meio
  for (int tentativa = 0; tentativa < 2; tentativa++) {
    Wire.beginTransmission(a); Wire.write(reg);
    if (Wire.endTransmission(tentativa == 0 ? false : true) != 0) continue;
    if (Wire.requestFrom(a, n) != n) continue;
    for (int i = 0; i < n; i++) b[i] = Wire.read();
    return true;
  }
  return false;
}

// leitura crua dos 3 eixos
bool lerBussola(int16_t& x, int16_t& y, int16_t& z) {
  uint8_t b[6];
  switch (chipBussola) {
    case BUSSOLA_QMC5883L:
      if (!bussolaLeBytes(0x0D, 0x00, b, 6)) return false;
      x = (int16_t) (b[1] << 8 | b[0]); y = (int16_t) (b[3] << 8 | b[2]); z = (int16_t) (b[5] << 8 | b[4]);
      return true;
    case BUSSOLA_QMC5883P:
      if (!bussolaLeBytes(0x2C, 0x01, b, 6)) return false;
      x = (int16_t) (b[1] << 8 | b[0]); y = (int16_t) (b[3] << 8 | b[2]); z = (int16_t) (b[5] << 8 | b[4]);
      return true;
    case BUSSOLA_HMC5883L:   // ordem X, Z, Y e MSB primeiro
      if (!bussolaLeBytes(0x1E, 0x03, b, 6)) return false;
      x = (int16_t) (b[0] << 8 | b[1]); z = (int16_t) (b[2] << 8 | b[3]); y = (int16_t) (b[4] << 8 | b[5]);
      return true;
    default:
      return false;
  }
}


// ===== calibração na flash (mesmas chaves do TesteGY271.ino) =====
void carregarCalibracao() {
  prefsBussola.begin("gy271", true);
  bussolaCalibrada = prefsBussola.getBool("ok", false);
  if (bussolaCalibrada) {
    calOffX = prefsBussola.getFloat("ox", 0); calOffY = prefsBussola.getFloat("oy", 0); calOffZ = prefsBussola.getFloat("oz", 0);
    calEscX = prefsBussola.getFloat("sx", 1); calEscY = prefsBussola.getFloat("sy", 1); calEscZ = prefsBussola.getFloat("sz", 1);
    calRaio = prefsBussola.getFloat("rr", 0);
  }
  prefsBussola.end();

  prefsBussola.begin("gy271o", true);   // orientação do sensor, salva pelo teste (teclas i e m)
  inverter180 = prefsBussola.getBool("inv", false);
  espelhar = prefsBussola.getBool("esp", false);
  prefsBussola.end();
}

void salvarCalibracao() {
  prefsBussola.begin("gy271", false);
  prefsBussola.putFloat("ox", calOffX); prefsBussola.putFloat("oy", calOffY); prefsBussola.putFloat("oz", calOffZ);
  prefsBussola.putFloat("sx", calEscX); prefsBussola.putFloat("sy", calEscY); prefsBussola.putFloat("sz", calEscZ);
  prefsBussola.putFloat("rr", calRaio);
  prefsBussola.putBool("ok", true);
  prefsBussola.end();
}


// ===== começo =====
// Chamar no setup(). Sem o sensor, chipBussola fica BUSSOLA_NENHUMA e o resto ignora a bússola.
void iniciarBussola() {
  if (!USAR_BUSSOLA) return;
  Wire.begin(PINO_SDA_BUSSOLA, PINO_SCL_BUSSOLA);
  Wire.setClock(100000);

  if (bussolaExiste(0x0D) && bussolaLeRegistro(0x0D, 0x0D) == 0xFF)      chipBussola = BUSSOLA_QMC5883L;
  else if (bussolaExiste(0x2C) && bussolaLeRegistro(0x2C, 0x00) == 0x80) chipBussola = BUSSOLA_QMC5883P;
  else if (bussolaExiste(0x1E) && bussolaLeRegistro(0x1E, 0x0A) == 'H')  chipBussola = BUSSOLA_HMC5883L;
  else if (bussolaExiste(0x0D))                                          chipBussola = BUSSOLA_QMC5883L;

  switch (chipBussola) {
    case BUSSOLA_QMC5883L:
      bussolaEscreve(0x0D, 0x0A, 0x80);  // soft reset
      delay(10);
      bussolaEscreve(0x0D, 0x0B, 0x01);  // período SET/RESET
      bussolaEscreve(0x0D, 0x09, 0x1D);  // contínuo, 200 Hz, 8 G, OSR 512
      break;
    case BUSSOLA_QMC5883P:
      bussolaEscreve(0x2C, 0x29, 0x06);  // sinal dos eixos (datasheet)
      bussolaEscreve(0x2C, 0x0B, 0x08);  // set/reset ligado, 8 G
      bussolaEscreve(0x2C, 0x0A, 0xC3);  // modo contínuo
      break;
    case BUSSOLA_HMC5883L:
      bussolaEscreve(0x1E, 0x00, 0x70);  // média de 8, 15 Hz
      bussolaEscreve(0x1E, 0x01, 0x20);  // ganho 1.3 G
      bussolaEscreve(0x1E, 0x02, 0x00);  // contínuo
      break;
    default:
      Serial.printf("Bússola: GY-271 não encontrado (SDA %d, SCL %d). Segue sem a seta.\n",
                    PINO_SDA_BUSSOLA, PINO_SCL_BUSSOLA);
      return;
  }
  delay(50);
  carregarCalibracao();
  Serial.printf("Bússola: chip %d, %s\n", chipBussola,
                bussolaCalibrada ? "calibrada" : "SEM calibração (Menu -> Calibrar bússola)");
}


// ===== calibração pelo navegador =====
void comecarCalibracao() {
  for (int e = 0; e < 3; e++) { calMin[e] = 32767; calMax[e] = -32768; pctCal[e] = 0; }
  inicioCal = millis();
  estadoCal = chipBussola == BUSSOLA_NENHUMA ? CAL_FALHOU : CAL_GIRANDO;
  precisaDesenhar = true;
}

void cancelarCalibracao() {
  if (estadoCal == CAL_GIRANDO) Serial.println("Calibração cancelada. A anterior continua valendo.");
  estadoCal = CAL_PARADA;
}

// uma leitura durante a calibração: guarda os extremos de cada eixo e vê se já girou o bastante
void passoCalibracao(int16_t x, int16_t y, int16_t z) {
  int16_t v[3] = {x, y, z};
  bool ima = abs(x) > LIMITE_IMA || abs(y) > LIMITE_IMA || abs(z) > LIMITE_IMA;
  if (!ima) {
    for (int e = 0; e < 3; e++) { calMin[e] = min(calMin[e], v[e]); calMax[e] = max(calMax[e], v[e]); }
  }
  float r[3];
  for (int e = 0; e < 3; e++) r[e] = calMax[e] > calMin[e] ? (calMax[e] - calMin[e]) / 2.0f : 0;
  float rRef = max(r[0], max(r[1], r[2]));   // o maior raio é a referência dos outros
  for (int e = 0; e < 3; e++) pctCal[e] = rRef > 0 ? (int) (100 * r[e] / rRef) : 0;

  // redesenha as barras de vez em quando (o ePaper é lento)
  static uint32_t ultimoDesenho = 0;
  if (millis() - ultimoDesenho > 2000) {
    ultimoDesenho = millis();
    if (telaAtual == TELA_CALIBRAR) precisaDesenhar = true;
  }

  uint32_t tempo = millis() - inicioCal;
  if (tempo > CAL_MIN_MS && rRef > RAIO_MINIMO &&
      pctCal[0] >= COBERTURA_OK && pctCal[1] >= COBERTURA_OK && pctCal[2] >= COBERTURA_OK) {
    calOffX = (calMax[0] + calMin[0]) / 2.0f; calOffY = (calMax[1] + calMin[1]) / 2.0f; calOffZ = (calMax[2] + calMin[2]) / 2.0f;
    float rMedio = (r[0] + r[1] + r[2]) / 3.0f;
    calEscX = rMedio / r[0]; calEscY = rMedio / r[1]; calEscZ = rMedio / r[2];
    calRaio = rMedio;
    bussolaCalibrada = true;
    temRumo = false;   // recomeça a média com a calibração nova
    salvarCalibracao();
    estadoCal = CAL_PRONTA;
    precisaDesenhar = true;
    Serial.printf("Bússola calibrada: off=(%.0f, %.0f, %.0f) esc=(%.2f, %.2f, %.2f)\n",
                  calOffX, calOffY, calOffZ, calEscX, calEscY, calEscZ);
  } else if (tempo > CAL_MAX_MS) {
    estadoCal = CAL_FALHOU;
    precisaDesenhar = true;
    Serial.println("Calibração: tempo esgotado sem girar em todas as direções.");
  }
}


// ===== rumo =====
float diferencaAngulo(float a, float b) {   // 0 a 180
  float d = fmodf(fabsf(a - b), 360.0f);
  return d > 180 ? 360 - d : d;
}

// Chamar no loop. Lê o sensor 10x por segundo e devolve true quando o rumo mudou o bastante para
// redesenhar a seta (mais de 20 graus, no máximo a cada 1,5 s: cada desenho no ePaper pisca).
bool atualizarBussola() {
  if (chipBussola == BUSSOLA_NENHUMA) return false;
  static uint32_t ultimaLeitura = 0;
  if (millis() - ultimaLeitura < 100) return false;
  ultimaLeitura = millis();

  int16_t x, y, z;
  if (!lerBussola(x, y, z)) return false;
  if (estadoCal == CAL_GIRANDO) {
    passoCalibracao(x, y, z);
    return false;
  }
  if (!bussolaCalibrada) return false;

  float cx = (x - calOffX) * calEscX;
  float cy = (y - calOffY) * calEscY;
  float cz = (z - calOffZ) * calEscZ;
  float campo = sqrtf(cx * cx + cy * cy + cz * cz);
  if (calRaio > 0 && fabsf(campo / calRaio - 1.0f) > TOLERANCIA_CAMPO) return false;   // ímã ou metal perto

  // rumo com o navegador mais ou menos deitado (sem compensar inclinação)
  float hx = cx, hy = cy;
  if (espelhar) hy = -hy;
  if (inverter180) { hx = -hx; hy = -hy; }
  float agora = atan2f(hy, hx) * 180.0f / PI + DECLINACAO + AJUSTE_MONTAGEM;

  if (!temRumo) { senoMedio = sinf(radians(agora)); cossenoMedio = cosf(radians(agora)); }
  senoMedio = 0.7f * senoMedio + 0.3f * sinf(radians(agora));
  cossenoMedio = 0.7f * cossenoMedio + 0.3f * cosf(radians(agora));
  rumo = fmodf(atan2f(senoMedio, cossenoMedio) * 180.0f / PI + 360.0f, 360.0f);
  temRumo = true;

  static uint32_t ultimoLog = 0;
  if (millis() - ultimoLog > 2000) {
    ultimoLog = millis();
    Serial.printf("Bússola: rumo %.0f\n", rumo);
  }

  static float rumoDesenhado = -1000;
  static uint32_t ultimoAviso = 0;
  if (diferencaAngulo(rumo, rumoDesenhado) > 20 && millis() - ultimoAviso > 1500) {
    rumoDesenhado = rumo;
    ultimoAviso = millis();
    return true;
  }
  return false;
}

// direção do setor i a partir de onde estou (0 = norte, 90 = leste)
double rumoAte(int i) {
  double f1 = radians(minhaLat), f2 = radians(setores[i].lat);
  double dl = radians(setores[i].lng - minhaLng);
  double b = atan2(sin(dl) * cos(f2), cos(f1) * sin(f2) - sin(f1) * cos(f2) * cos(dl));
  return fmod(b * 180.0 / PI + 360.0, 360.0);
}

// ângulo da seta na tela para o setor i (0 = para cima, 90 = para a direita).
// false = sem seta: sem bússola, sem posição, ou perto demais para a posição do WiFi dizer o lado.
bool anguloDaSeta(int i, float& angulo) {
  if (!temRumo || minhaLat == 0 || setores[i].lat == 0) return false;
  if (distanciaAte(i) < DISTANCIA_SEM_SETA) return false;
  angulo = fmodf((float) rumoAte(i) - rumo + 360.0f, 360.0f);
  return true;
}
