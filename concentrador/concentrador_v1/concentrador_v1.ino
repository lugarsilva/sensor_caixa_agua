/*
* ============================================================
*  CONCENTRADOR DE NÍVEL DE ÁGUA - ETAPA 2 (v8 - NRF24L01+ + Tópicos por Sensor)
*  ESP32 38 pinos + NRF24L01+ PA LNA + Wi-Fi + MQTT + Telegram + LittleFS
*  
*  MUDANÇAS PRINCIPAIS:
*  - Tópico de leitura dinâmico: casa/caixa_agua/leitura/{sensorId}
*  - Fila offline (LittleFS) agora identifica o sensor_id para publicar no tópico correto
*  - Substituído ESP-NOW por NRF24L01+ PA LNA (canal fixo 76)
*  - ZERO CONFLITO com canal do roteador Wi-Fi
*  - Novos nomes de tags JSON mais claros
*  - Suporta múltiplos sensores (até 6 pipes)
*  - Usa Hardware SPI (pinos padrão do ESP32)
*  
*  PINAGEM NRF24L01+ (Hardware SPI):
*    CE   → GPIO 4
*    CSN  → GPIO 5  (ou 5, conforme sua montagem)
*    SCK  → GPIO 18 (Hardware SPI)
*    MOSI → GPIO 23 (Hardware SPI)
*    MISO → GPIO 19 (Hardware SPI)
*    VCC  → 3.3V (com capacitor 47-100µF!)
*    GND  → GND
*  
*  BIBLIOTECAS NECESSÁRIAS:
*    - RF24 (por TMRh20)
*    - PubSubClient (por Nick O'Leary)
*    - ArduinoJson (por Benoit Blanchon)
*    - UniversalTelegramBot (por Brian Lough)
* ============================================================
*/
#include "secrets.h"  // ← Importa as credenciais do arquivo separado
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SPI.h>
#include <RF24.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
#include <UniversalTelegramBot.h>
#include <LittleFS.h>
#include <Preferences.h>
#include <time.h>

// ============================================================
//  CONFIGURAÇÕES DE REDE
// ============================================================

const char* MQTT_CLIENT_ID = "concentrador_agua";

const char* MQTT_TOPIC_BASE_LEITURA = "casa/caixa_agua/leitura";
const char* MQTT_TOPIC_CONFIG       = "casa/caixa_agua/config/set";
const char* MQTT_TOPIC_STATUS       = "casa/caixa_agua/status";

const char* NTP_SERVER = "pool.ntp.org";
const long  GMT_OFFSET_SEC = -3 * 3600;
const int   DAYLIGHT_OFFSET_SEC = 0;

// ============================================================
//  CONFIGURAÇÕES DO NRF24L01+
// ============================================================
#define NRF24_CE_PIN   4
#define NRF24_CSN_PIN  5
const uint8_t NRF24_CHANNEL = 76;

const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";
const uint8_t ENDERECOS_SENSORES[][6] = { "SNS01", "SNS02", "SNS03" };
const int NUM_SENSORES_ESPERADOS = 3;

// ============================================================
//  CONFIGURAÇÕES PADRÃO DA CAIXA
// ============================================================
const uint32_t DEFAULT_SLEEP_TIME_SEC = 15;
const uint8_t  DEFAULT_NUM_LEITURAS   = 5;

// 0 = Retangular, 1 = Cilíndrica Perfeita, 2 = Cônica (Tronco de Cone)
const int      DEFAULT_FORMATO        = 2; 

const float    DEFAULT_LARGURA_CM           = 100.0;  // utilizado somente no formato 0 = retangular
const float    DEFAULT_COMPRIMENTO_CM       = 100.0;  // utilizado somente no formato 0 = retangular
const float    DEFAULT_DIAMETRO_SUPERIOR_CM = 151.0;  // Boca da caixa (mais larga)
const float    DEFAULT_DIAMETRO_INFERIOR_CM = 116.0;  // Base da caixa (mais estreita)

const float    DEFAULT_ALTURA_MAX_CM  = 0.97;  // Sensor → Fundo (caixa vazia)
const float    DEFAULT_ALTURA_MIN_CM  = 30.0;  // Sensor → Água (caixa cheia)

const float STATUS_CHEIA_PCT  = 90.0;
const float STATUS_NORMAL_PCT = 50.0;
const float STATUS_BAIXO_PCT  = 20.0;

// ============================================================
//  PROTOCOLO E ESTRUTURAS
// ============================================================
#define MSG_PEDIR_CONFIG  1
#define MSG_RESP_CONFIG   2
#define MSG_DADOS         3
#define MSG_ACK           4

typedef struct __attribute__((packed)) {
  uint8_t  tipo;
  uint8_t  sensorId;
  uint8_t  versao;
  union {
    struct {
      uint32_t sleepTimeSec;
      uint8_t  numLeituras;
    } config;
    struct {
      float    distanciaCm;
      float    tensaoBateria;
      uint32_t bootCount;
      int8_t   rssi;
    } dados;
  };
} rf24_message_t;

struct CaixaPerfil {
  uint8_t  sensorId;
  int      formato;
  float    larguraCm;
  float    comprimentoCm;
  float    diametroSuperiorCm;
  float    diametroInferiorCm;
  float    alturaMaxCm;
  float    alturaMinCm;
  uint32_t sleepTimeSec;
  uint8_t  numLeituras;
};

// ============================================================
//  VARIÁVEIS GLOBAIS
// ============================================================
WiFiClientSecure wifiClient;
PubSubClient mqttClient(wifiClient);
UniversalTelegramBot telegramBot(TELEGRAM_BOT_TOKEN, wifiClient);
Preferences prefs;
RF24 radio(NRF24_CE_PIN, NRF24_CSN_PIN);

String ultimoStatus[256];
bool timeSynced = false;
unsigned long lastWiFiCheck = 0;
const unsigned long WIFI_CHECK_INTERVAL = 30000;

// ============================================================
//  PROTÓTIPOS
// ============================================================
void setupWiFi();
bool checkWiFi();
void setupMQTT();
bool connectMQTT();
bool checkMQTT();
void setupLittleFS();
void setupNRF24();
CaixaPerfil carregarPerfil(uint8_t sensorId);
void salvarPerfil(const CaixaPerfil &perfil);
float calcularVolumeLitros(float distanciaCm, const CaixaPerfil &perfil);
float calcularPercentual(float distanciaCm, const CaixaPerfil &perfil);
String determinarStatus(float distanciaCm, const CaixaPerfil &perfil);
void enviarTelegram(String mensagem);
void verificarMudancaStatus(uint8_t sensorId, String novoStatus, float litros);
void salvarLeituraNaFila(JsonDocument& doc);
void processarFila();
void processarMensagensRF24();
void enviarRespostaParaSensor(uint8_t sensorId, const rf24_message_t &resp);
void enviarACKParaSensor(uint8_t sensorId);
unsigned long getTimestamp();
void checkTimeSync();

// ============================================================
//  CALLBACKS
// ============================================================
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String topicStr = String(topic);
  if (topicStr == MQTT_TOPIC_CONFIG) {
    JsonDocument doc;
    if (deserializeJson(doc, payload, length)) return;
    
    uint8_t sensorId = doc["sensorId"] | 0;
    if (sensorId == 0) return;
    
    CaixaPerfil perfil = carregarPerfil(sensorId);
    
    if (doc.containsKey("formato"))             perfil.formato             = doc["formato"];
    if (doc.containsKey("larguraCm"))           perfil.larguraCm           = doc["larguraCm"];
    if (doc.containsKey("comprimentoCm"))       perfil.comprimentoCm       = doc["comprimentoCm"];
    if (doc.containsKey("diametroSuperiorCm"))  perfil.diametroSuperiorCm  = doc["diametroSuperiorCm"];
    if (doc.containsKey("diametroInferiorCm"))  perfil.diametroInferiorCm  = doc["diametroInferiorCm"]; // NOVO
    if (doc.containsKey("alturaMaxCm"))         perfil.alturaMaxCm         = doc["alturaMaxCm"];
    if (doc.containsKey("alturaMinCm"))         perfil.alturaMinCm         = doc["alturaMinCm"];
    if (doc.containsKey("sleepTimeSec"))        perfil.sleepTimeSec        = doc["sleepTimeSec"].as<uint32_t>();
    if (doc.containsKey("numLeituras"))         perfil.numLeituras         = doc["numLeituras"].as<uint8_t>();
    
    salvarPerfil(perfil);
  }
}

void setupWiFi() {
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 30) {
    delay(500);
    tentativas++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
  }
}

bool checkWiFi() {
  unsigned long now = millis();
  if (now - lastWiFiCheck < WIFI_CHECK_INTERVAL) return WiFi.status() == WL_CONNECTED;
  lastWiFiCheck = now;
  if (WiFi.status() != WL_CONNECTED) {
    WiFi.disconnect();
    WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
    int tentativas = 0;
    while (WiFi.status() != WL_CONNECTED && tentativas < 10) {
      delay(500);
      tentativas++;
    }
  }
  return WiFi.status() == WL_CONNECTED;
}

unsigned long getTimestamp() {
  time_t now = time(nullptr);
  return (now < 100000) ? (millis() / 1000) : (unsigned long)now;
}

void checkTimeSync() {
  if (!timeSynced && time(nullptr) > 100000) {
    timeSynced = true;
    Serial.println("[NTP] Tempo sincronizado!");
  }
}

void setupMQTT() {
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(2048);
  wifiClient.setInsecure();
}

bool connectMQTT() {
  if (mqttClient.connected()) return true;
  if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD)) {
    mqttClient.subscribe(MQTT_TOPIC_CONFIG);
    return true;
  }
  return false;
}

bool checkMQTT() {
  if (!mqttClient.connected()) return connectMQTT();
  mqttClient.loop();
  return true;
}

void setupNRF24() {
  if (!radio.begin()) {
    Serial.println("[NRF24] ❌ ERRO! Hardware não encontrado.");
    return;
  }
  radio.setChannel(NRF24_CHANNEL);
  radio.setPALevel(RF24_PA_MAX);
  radio.setDataRate(RF24_250KBPS);
  radio.setAutoAck(true);
  radio.setRetries(5, 15);
  radio.setCRCLength(RF24_CRC_16);
  radio.openReadingPipe(0, ENDERECO_CONCENTRADOR);
  for (int i = 0; i < NUM_SENSORES_ESPERADOS && i < 5; i++) {
    radio.openReadingPipe(i + 1, ENDERECOS_SENSORES[i]);
  }
  radio.startListening();
  Serial.println("[NRF24] ✅ Inicializado e escutando.");
}

void enviarRespostaParaSensor(uint8_t sensorId, const rf24_message_t &resp) {
  if (sensorId == 0 || sensorId > NUM_SENSORES_ESPERADOS) return;
  radio.stopListening();
  radio.openWritingPipe(ENDERECOS_SENSORES[sensorId - 1]);
  radio.write(&resp, sizeof(resp));
  radio.openReadingPipe(0, ENDERECO_CONCENTRADOR);
  radio.startListening();
}

void enviarACKParaSensor(uint8_t sensorId) {
  rf24_message_t ack;
  memset(&ack, 0, sizeof(ack));
  ack.tipo = MSG_ACK;
  ack.sensorId = sensorId;
  ack.versao = 1;
  enviarRespostaParaSensor(sensorId, ack);
}

// ============================================================
//  NVS - Perfis
// ============================================================
CaixaPerfil carregarPerfil(uint8_t sensorId) {
  CaixaPerfil perfil;
  perfil.sensorId             = sensorId;
  perfil.formato              = DEFAULT_FORMATO;
  perfil.larguraCm            = DEFAULT_LARGURA_CM;
  perfil.comprimentoCm        = DEFAULT_COMPRIMENTO_CM;
  perfil.diametroSuperiorCm   = DEFAULT_DIAMETRO_SUPERIOR_CM;
  perfil.diametroInferiorCm   = DEFAULT_DIAMETRO_INFERIOR_CM;
  perfil.alturaMaxCm          = DEFAULT_ALTURA_MAX_CM;
  perfil.alturaMinCm          = DEFAULT_ALTURA_MIN_CM;
  perfil.sleepTimeSec         = DEFAULT_SLEEP_TIME_SEC;
  perfil.numLeituras          = DEFAULT_NUM_LEITURAS;
  
  prefs.begin("caixas", true);
  String json = prefs.getString(("s" + String(sensorId)).c_str(), "");
  prefs.end();
  
  if (json.length() > 0) {
    JsonDocument doc;
    if (!deserializeJson(doc, json)) {
      if (doc.containsKey("formato"))             perfil.formato             = doc["formato"];
      if (doc.containsKey("larguraCm"))           perfil.larguraCm           = doc["larguraCm"];
      if (doc.containsKey("comprimentoCm"))       perfil.comprimentoCm       = doc["comprimentoCm"];
      if (doc.containsKey("diametroSuperiorCm"))  perfil.diametroSuperiorCm  = doc["diametroSuperiorCm"];
      if (doc.containsKey("diametroInferiorCm"))  perfil.diametroInferiorCm  = doc["diametroInferiorCm"];
      if (doc.containsKey("alturaMaxCm"))         perfil.alturaMaxCm         = doc["alturaMaxCm"];
      if (doc.containsKey("alturaMinCm"))         perfil.alturaMinCm         = doc["alturaMinCm"];
      if (doc.containsKey("sleepTimeSec"))        perfil.sleepTimeSec        = doc["sleepTimeSec"].as<uint32_t>();
      if (doc.containsKey("numLeituras"))         perfil.numLeituras         = doc["numLeituras"].as<uint8_t>();
    }
  }
  return perfil;
}

void salvarPerfil(const CaixaPerfil &perfil) {
  JsonDocument doc;
  doc["sensorId"]             = perfil.sensorId;
  doc["formato"]              = perfil.formato;
  doc["larguraCm"]            = perfil.larguraCm;
  doc["comprimentoCm"]        = perfil.comprimentoCm;
  doc["diametroSuperiorCm"]   = perfil.diametroSuperiorCm;
  doc["diametroInferiorCm"]   = perfil.diametroInferiorCm;
  doc["alturaMaxCm"]          = perfil.alturaMaxCm;
  doc["alturaMinCm"]          = perfil.alturaMinCm;
  doc["sleepTimeSec"]         = perfil.sleepTimeSec;
  doc["numLeituras"]          = perfil.numLeituras;
  
  String json;
  serializeJson(doc, json);
  prefs.begin("caixas", false);
  prefs.putString(("s" + String(perfil.sensorId)).c_str(), json);
  prefs.end();
}

// ============================================================
//  CÁLCULOS (ATUALIZADO PARA TRONCO DE CONE)
// ============================================================
float calcularVolumeLitros(float distanciaCm, const CaixaPerfil &perfil) {
  float alturaAguaCm = perfil.alturaMaxCm - distanciaCm;
  if (alturaAguaCm < 0) alturaAguaCm = 0;
  
  float alturaUtil = perfil.alturaMaxCm - perfil.alturaMinCm;
  if (alturaAguaCm > alturaUtil) alturaAguaCm = alturaUtil;

  float volumeCm3 = 0;

  if (perfil.formato == 0) { // Retangular
    volumeCm3 = alturaAguaCm * perfil.larguraCm * perfil.comprimentoCm;
  } 
  else if (perfil.formato == 1) { // Cilíndrica Perfeita
    float raio = perfil.diametroSuperiorCm / 2.0;
    volumeCm3 = 3.14159 * raio * raio * alturaAguaCm;
  } 
  else if (perfil.formato == 2) { // Cônica / Tronco de Cone (NOVO!)
    float r_inf = perfil.diametroInferiorCm / 2.0;
    float r_sup = perfil.diametroSuperiorCm / 2.0;
    
    // Calcula o raio exato na altura atual da água (interpolação linear)
    float r_agua = r_inf + (r_sup - r_inf) * (alturaAguaCm / alturaUtil);
    
    // Fórmula do volume do tronco de cone: V = (π * h / 3) * (R² + R*r + r²)
    volumeCm3 = (3.14159 * alturaAguaCm / 3.0) * 
                ( (r_inf * r_inf) + (r_inf * r_agua) + (r_agua * r_agua) );
  }

  return volumeCm3 / 1000.0; // Converte cm³ para Litros
}

float calcularPercentual(float distanciaCm, const CaixaPerfil &perfil) {
  float alturaTotal = perfil.alturaMaxCm - perfil.alturaMinCm;
  float alturaAgua = perfil.alturaMaxCm - distanciaCm;
  if (alturaAgua < 0) alturaAgua = 0;
  float pct = (alturaAgua / alturaTotal) * 100.0;
  if (pct < 0) pct = 0;
  if (pct > 100) pct = 100;
  return pct;
}

String determinarStatus(float distanciaCm, const CaixaPerfil &perfil) {
  float pct = calcularPercentual(distanciaCm, perfil);
  if (pct > STATUS_CHEIA_PCT) return "cheia";
  if (pct > STATUS_NORMAL_PCT) return "normal";
  if (pct > STATUS_BAIXO_PCT) return "baixo";
  return "critico";
}

// ============================================================
//  TELEGRAM E ALERTAS
// ============================================================
void enviarTelegram(String mensagem) {
  if (!checkWiFi()) return;
  telegramBot.sendMessage(TELEGRAM_CHAT_ID, mensagem, "");
}

void verificarMudancaStatus(uint8_t sensorId, String novoStatus, float litros) {
  String key = "st_" + String(sensorId);
  prefs.begin("status", true);
  String statusAnterior = prefs.getString(key.c_str(), "desconhecido");
  prefs.end();
  
  if (statusAnterior != novoStatus) {
    bool deveAlertar = false;
    String tipoAlerta = "";
    
    if (statusAnterior == "normal" && novoStatus == "baixo") {
      deveAlertar = true;
      tipoAlerta = "⚠️ NÍVEL BAIXO";
    } else if (statusAnterior == "baixo" && novoStatus == "critico") {
      deveAlertar = true;
      tipoAlerta = "🚨 NÍVEL CRÍTICO";
    }
    
    if (deveAlertar) {
      String mensagem = tipoAlerta + " - CAIXA D'ÁGUA\n\n";
      mensagem += "📍 Sensor/Caixa: " + String(sensorId) + "\n";
      mensagem += "📉 Transição: " + statusAnterior + " → " + novoStatus + "\n";
      mensagem += "💧 Volume atual: " + String(litros, 1) + " L\n";
      enviarTelegram(mensagem);
    }
    
    prefs.begin("status", false);
    prefs.putString(key.c_str(), novoStatus);
    prefs.end();
    ultimoStatus[sensorId] = novoStatus;
  }
}

// ============================================================
//  LITTLEFS
// ============================================================
void setupLittleFS() {
  if (!LittleFS.begin(true)) {
    Serial.println("[LITTLEFS] Erro ao montar!");
    return;
  }
}

void salvarLeituraNaFila(JsonDocument& doc) {
  File file = LittleFS.open("/queue.jsonl", "a");
  if (file) {
    String jsonLine;
    serializeJson(doc, jsonLine);
    file.println(jsonLine);
    file.close();
  }
}

void processarFila() {
  if (!LittleFS.exists("/queue.jsonl")) return;
  File file = LittleFS.open("/queue.jsonl", "r");
  if (!file) return;
  int count = 0;
  while (file.available()) {
    String line = file.readStringUntil('\n');
    if (line.length() > 0) {
      JsonDocument doc;
      if (deserializeJson(doc, line) == DeserializationError::Ok) {
        uint8_t sensorId = doc["sensor_id"] | 1;
        String topic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + sensorId;
        if (mqttClient.publish(topic.c_str(), line.c_str())) count++;
      }
    }
  }
  file.close();
  LittleFS.remove("/queue.jsonl");
}

// ============================================================
//  PROCESSAR MENSAGENS
// ============================================================
void processarMensagensRF24() {
  uint8_t pipe;
  while (radio.available(&pipe)) {
    rf24_message_t msg;
    radio.read(&msg, sizeof(msg));
    
    if (msg.tipo == MSG_PEDIR_CONFIG) {
      CaixaPerfil perfil = carregarPerfil(msg.sensorId);
      rf24_message_t resp;
      memset(&resp, 0, sizeof(resp));
      resp.tipo = MSG_RESP_CONFIG;
      resp.sensorId = msg.sensorId;
      resp.versao = 1;
      resp.config.sleepTimeSec = perfil.sleepTimeSec;
      resp.config.numLeituras  = perfil.numLeituras;
      enviarRespostaParaSensor(msg.sensorId, resp);
      
    } else if (msg.tipo == MSG_DADOS) {
      CaixaPerfil perfil = carregarPerfil(msg.sensorId);
      float litros = calcularVolumeLitros(msg.dados.distanciaCm, perfil);
      float pct    = calcularPercentual(msg.dados.distanciaCm, perfil);
      String status = determinarStatus(msg.dados.distanciaCm, perfil);
      
      enviarACKParaSensor(msg.sensorId);
      
      JsonDocument doc;
      doc["timestamp"]        = getTimestamp();
      doc["sensor_id"]        = msg.sensorId;
      doc["distancia_cm"]     = msg.dados.distanciaCm;
      doc["volume_litros"]    = litros;
      doc["percentual"]       = pct;
      doc["status"]           = status;
      doc["tensao_bateria_v"] = msg.dados.tensaoBateria;
      
      String jsonStr;
      serializeJson(doc, jsonStr);
      
      String leituraTopic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + msg.sensorId;
      if (checkWiFi() && checkMQTT()) {
        if (mqttClient.publish(leituraTopic.c_str(), jsonStr.c_str())) {
          processarFila();
        } else {
          salvarLeituraNaFila(doc);
        }
      } else {
        salvarLeituraNaFila(doc);
      }
      
      verificarMudancaStatus(msg.sensorId, status, litros);
      
      if (mqttClient.connected()) {
        String statusTopic = String(MQTT_TOPIC_STATUS) + "/" + String(msg.sensorId);
        mqttClient.publish(statusTopic.c_str(), status.c_str(), true);
      }
    }
  }
}

// ============================================================
//  SETUP & LOOP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n[SYSTEM] Iniciando Concentrador v9 (Suporte Cônico)...");
  setupLittleFS();
  setupNRF24();
  setupWiFi();
  setupMQTT();
  if (checkWiFi()) connectMQTT();
  Serial.println("[SYSTEM] ✅ Pronto!");
}

void loop() {
  checkTimeSync();
  processarMensagensRF24();
  if (checkWiFi()) checkMQTT();
  delay(10);
}