# Código Fonte do Concentrador ESP32

## 🎯 Visão Geral

Este documento contém o código fonte completo do concentrador ESP32, responsável por:

- Receber dados dos sensores via NRF24L01+
- Processar geometria da caixa (cálculo de volume para 3 formatos)
- Determinar status (cheia, normal, baixo, crítico)
- Publicar dados no broker MQTT
- Enviar configurações aos sensores
- Gerenciar fila offline (LittleFS)
- Enviar alertas inteligentes via OneSignal
- Persistir perfis de caixas no NVS

---

## 📁 Estrutura de Arquivos

```
concentrador_v1/
├── concentrador_v1.ino    ← Código principal
├── secrets.h              ← Credenciais (NÃO vai para o GitHub)
└── secrets.example.h      ← Template público
```

---

## 📄 Arquivo: secrets.example.h

```cpp
/*
 * ============================================================
 *  TEMPLATE DE CREDENCIAIS - CONCENTRADOR
 *  Copie este arquivo para "secrets.h" e preencha com seus dados
 *  
 *  ⚠️  NÃO FAÇA COMMIT DO ARQUIVO "secrets.h" NO GITHUB!
 * ============================================================
 */
#ifndef SECRETS_H
#define SECRETS_H

// ============================================================
//  WI-FI
// ============================================================
const char* WIFI_SSID     = "SEU_SSID_WIFI";
const char* WIFI_PASSWORD = "SUA_SENHA_WIFI";

// ============================================================
//  MQTT (HiveMQ Cloud)
// ============================================================
const char* MQTT_HOST     = "seu-cluster.hivemq.com";
const int   MQTT_PORT     = 8883;
const char* MQTT_USER     = "SEU_USUARIO_MQTT";
const char* MQTT_PASSWORD = "SUA_SENHA_MQTT";

// ============================================================
//  ONESIGNAL (para notificações push)
// ============================================================
const char* ONESIGNAL_APP_ID       = "SEU_APP_ID_ONESIGNAL";
const char* ONESIGNAL_REST_API_KEY = "SUA_REST_API_KEY_ONESIGNAL";
const char* ONESIGNAL_DASHBOARD_URL = "http://seu-dominio.duckdns.org:3001";

// ============================================================
//  NTP (Servidor de hora)
// ============================================================
const char* NTP_SERVER = "pool.ntp.org";
const long  GMT_OFFSET_SEC = -3 * 3600;  // UTC-3 (Brasília)
const int   DAYLIGHT_OFFSET_SEC = 0;

#endif // SECRETS_H
```

---

## 📄 Arquivo: concentrador_v1.ino (Código Completo)

```cpp
/*
* ============================================================
*  CONCENTRADOR DE NÍVEL DE ÁGUA - v11 (OneSignal Direto)
*  ESP32 38 pinos + NRF24L01+ PA LNA + Wi-Fi + MQTT + OneSignal + LittleFS
*  
*  FUNCIONALIDADES:
*  - Recebe dados de até 6 sensores via NRF24L01+
*  - Processa geometria da caixa (retangular, cilíndrica, cônica)
*  - Calcula volume, percentual e status
*  - Publica no broker MQTT (HiveMQ Cloud)
*  - Envia configurações aos sensores
*  - Gerencia fila offline (LittleFS)
*  - Envia alertas via OneSignal (push notifications)
*  - Persiste perfis no NVS (Preferences)
*  
*  PINAGEM:
*  NRF24L01+ (Hardware SPI):
*    CE   → GPIO 4
*    CSN  → GPIO 5
*    SCK  → GPIO 18 (Hardware SPI)
*    MOSI → GPIO 23 (Hardware SPI)
*    MISO → GPIO 19 (Hardware SPI)
*    VCC  → 3.3V (com capacitor 100µF!)
*    GND  → GND
*  
*  BIBLIOTECAS NECESSÁRIAS:
*    - RF24 (por TMRh20)
*    - PubSubClient (por Nick O'Leary)
*    - ArduinoJson (por Benoit Blanchon)
*    - LittleFS (nativo do ESP32)
*    - Preferences (nativo do ESP32)
* ============================================================
*/

#include "secrets.h"
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <SPI.h>
#include <RF24.h>
#include <PubSubClient.h>
#include <ArduinoJson.h>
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

// ============================================================
//  ONESIGNAL (para notificações push)
// ============================================================
const char* ONESIGNAL_API_URL = "onesignal.com";
const int   ONESIGNAL_API_PORT = 443;
const char* ONESIGNAL_API_PATH = "/api/v1/notifications";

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
//  CONFIGURAÇÕES PADRÃO DA CAIXA (Fortlev 1000L)
// ============================================================
const uint32_t DEFAULT_SLEEP_TIME_SEC = 300;  // 5 minutos
const uint8_t  DEFAULT_NUM_LEITURAS   = 5;

// 0 = Retangular, 1 = Cilíndrica Perfeita, 2 = Cônica (Tronco de Cone)
const int      DEFAULT_FORMATO        = 2; 

const float    DEFAULT_LARGURA_CM           = 100.0;
const float    DEFAULT_COMPRIMENTO_CM       = 100.0;
const float    DEFAULT_DIAMETRO_SUPERIOR_CM = 152.0;  // Boca da caixa
const float    DEFAULT_DIAMETRO_INFERIOR_CM = 116.0;  // Base da caixa

const float    DEFAULT_ALTURA_MAX_CM  = 97.0;  // Sensor → Fundo (caixa vazia)
const float    DEFAULT_ALTURA_MIN_CM  = 31.0;  // Sensor → Água (caixa cheia)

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
WiFiClientSecure onesignalClient;
PubSubClient mqttClient(wifiClient);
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
void imprimirPerfil(const CaixaPerfil &perfil);
float calcularVolumeLitros(float distanciaCm, const CaixaPerfil &perfil);
float calcularPercentual(float distanciaCm, const CaixaPerfil &perfil);
String determinarStatus(float distanciaCm, const CaixaPerfil &perfil);
void enviarOneSignal(String titulo, String mensagem, String url);
void verificarMudancaStatus(uint8_t sensorId, String novoStatus, float litros, float percentual);
void salvarLeituraNaFila(JsonDocument& doc);
void processarFila();
void processarMensagensRF24();
void enviarRespostaParaSensor(uint8_t sensorId, const rf24_message_t &resp);
void enviarACKParaSensor(uint8_t sensorId);
uint32_t getTimestamp();
void checkTimeSync();

// ============================================================
//  CALLBACK MQTT
// ============================================================
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String topicStr = String(topic);
  Serial.printf("\n[MQTT] ✅ Mensagem recebida em: %s\n", topicStr.c_str());
  
  if (topicStr == MQTT_TOPIC_CONFIG) {
    JsonDocument doc;
    if (deserializeJson(doc, payload, length)) {
      Serial.println("[MQTT] ❌ Erro ao fazer parse do JSON");
      return;
    }
    
    uint8_t sensorId = doc["sensorId"] | 0;
    if (sensorId == 0) {
      Serial.println("[MQTT] ❌ ERRO: sensorId obrigatório!");
      return;
    }
    
    Serial.printf("[MQTT] Configurando sensor %d...\n", sensorId);
    CaixaPerfil perfil = carregarPerfil(sensorId);
    
    if (doc.containsKey("formato"))             perfil.formato             = doc["formato"];
    if (doc.containsKey("larguraCm"))           perfil.larguraCm           = doc["larguraCm"];
    if (doc.containsKey("comprimentoCm"))       perfil.comprimentoCm       = doc["comprimentoCm"];
    if (doc.containsKey("diametroSuperiorCm"))  perfil.diametroSuperiorCm  = doc["diametroSuperiorCm"];
    if (doc.containsKey("diametroInferiorCm"))  perfil.diametroInferiorCm  = doc["diametroInferiorCm"];
    if (doc.containsKey("alturaMaxCm"))         perfil.alturaMaxCm         = doc["alturaMaxCm"];
    if (doc.containsKey("alturaMinCm"))         perfil.alturaMinCm         = doc["alturaMinCm"];
    if (doc.containsKey("sleepTimeSec"))        perfil.sleepTimeSec        = doc["sleepTimeSec"].as<uint32_t>();
    if (doc.containsKey("numLeituras"))         perfil.numLeituras         = doc["numLeituras"].as<uint8_t>();
    
    Serial.println("[MQTT] Novo perfil recebido:");
    imprimirPerfil(perfil);
    
    salvarPerfil(perfil);
    Serial.println("[NVS] ✅ Perfil salvo com sucesso no NVS!\n");
  }
}

// ============================================================
//  WI-FI
// ============================================================
void setupWiFi() {
  Serial.print("[WIFI] Conectando a ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 30) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" OK!");
    Serial.print("[WIFI] IP: ");
    Serial.println(WiFi.localIP());
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
  } else {
    Serial.println(" FALHA!");
  }
}

bool checkWiFi() {
  unsigned long now = millis();
  if (now - lastWiFiCheck < WIFI_CHECK_INTERVAL) return WiFi.status() == WL_CONNECTED;
  lastWiFiCheck = now;
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[WIFI] Reconectando...");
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

uint32_t getTimestamp() {
  time_t now = time(nullptr);
  return (now < 1600000000) ? (uint32_t)(millis() / 1000) : (uint32_t)now;
}

void checkTimeSync() {
  if (!timeSynced && time(nullptr) > 1600000000) {
    timeSynced = true;
    Serial.println("[NTP] ✅ Tempo sincronizado!");
  }
}

// ============================================================
//  MQTT
// ============================================================
void setupMQTT() {
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(2048);
  wifiClient.setInsecure();
}

bool connectMQTT() {
  if (mqttClient.connected()) return true;
  Serial.print("[MQTT] Conectando ao broker...");
  if (mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD)) {
    Serial.println(" OK!");
    mqttClient.subscribe(MQTT_TOPIC_CONFIG);
    Serial.printf("[MQTT] Inscrito em: %s\n", MQTT_TOPIC_CONFIG);
    return true;
  }
  Serial.println(" FALHA!");
  return false;
}

bool checkMQTT() {
  if (!mqttClient.connected()) return connectMQTT();
  mqttClient.loop();
  return true;
}

// ============================================================
//  NRF24L01+
// ============================================================
void setupNRF24() {
  Serial.println("[NRF24] Inicializando...");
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
    Serial.printf("[NVS] ✅ Perfil encontrado no NVS para sensor %d\n", sensorId);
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
  } else {
    Serial.printf("[NVS] ⚠️ Perfil NÃO encontrado no NVS. Usando valores padrão.\n");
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

void imprimirPerfil(const CaixaPerfil &perfil) {
  Serial.println("----------------------------------------");
  Serial.printf("  PERFIL DO SENSOR %d\n", perfil.sensorId);
  Serial.println("----------------------------------------");
  Serial.printf("  Formato:              %d (2=Cônica)\n", perfil.formato);
  Serial.printf("  Diâmetro Superior:    %.1f cm\n", perfil.diametroSuperiorCm);
  Serial.printf("  Diâmetro Inferior:    %.1f cm\n", perfil.diametroInferiorCm);
  Serial.printf("  Altura Máx (vazia):   %.1f cm\n", perfil.alturaMaxCm);
  Serial.printf("  Altura Mín (cheia):   %.1f cm\n", perfil.alturaMinCm);
  Serial.printf("  Sleep:                %u seg\n", perfil.sleepTimeSec);
  Serial.println("----------------------------------------");
}

// ============================================================
//  CÁLCULOS GEOMÉTRICOS
// ============================================================
float calcularVolumeLitros(float distanciaCm, const CaixaPerfil &perfil) {
  float alturaAguaCm = perfil.alturaMaxCm - distanciaCm;
  if (alturaAguaCm < 0) alturaAguaCm = 0;
  
  float alturaUtil = perfil.alturaMaxCm - perfil.alturaMinCm;
  if (alturaAguaCm > alturaUtil) alturaAguaCm = alturaUtil;
  if (alturaUtil <= 0) return 0;

  float volumeCm3 = 0;

  if (perfil.formato == 0) { // Retangular
    volumeCm3 = alturaAguaCm * perfil.larguraCm * perfil.comprimentoCm;
  } 
  else if (perfil.formato == 1) { // Cilíndrica Perfeita
    float raio = perfil.diametroSuperiorCm / 2.0;
    volumeCm3 = 3.14159 * raio * raio * alturaAguaCm;
  } 
  else if (perfil.formato == 2) { // Cônica / Tronco de Cone
    float r_inf = perfil.diametroInferiorCm / 2.0;
    float r_sup = perfil.diametroSuperiorCm / 2.0;
    float r_agua = r_inf + (r_sup - r_inf) * (alturaAguaCm / alturaUtil);
    
    volumeCm3 = (3.14159 * alturaAguaCm / 3.0) * 
                ((r_inf * r_inf) + (r_inf * r_agua) + (r_agua * r_agua));
  }

  return volumeCm3 / 1000.0;
}

float calcularPercentual(float distanciaCm, const CaixaPerfil &perfil) {
  float alturaTotal = perfil.alturaMaxCm - perfil.alturaMinCm;
  if (alturaTotal <= 0) return 0;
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
//  ONESIGNAL - ENVIO DE PUSH
// ============================================================
void enviarOneSignal(String titulo, String mensagem, String url) {
  if (!checkWiFi()) {
    Serial.println("[ONESIGNAL] ❌ Sem conexão Wi-Fi. Push não enviado.");
    return;
  }
  
  Serial.println("[ONESIGNAL] 📤 Enviando notificação push...");
  
  JsonDocument doc;
  doc["app_id"] = ONESIGNAL_APP_ID;
  doc["included_segments"].Add("Subscribed Users");
  
  JsonObject headings = doc["headings"].to<JsonObject>();
  headings["en"] = titulo;
  
  JsonObject contents = doc["contents"].to<JsonObject>();
  contents["en"] = mensagem;
  
  if (url.length() > 0) {
    doc["url"] = url;
  }
  
  String payload;
  serializeJson(doc, payload);
  
  String authHeader = "Basic ";
  authHeader += ONESIGNAL_REST_API_KEY;
  
  onesignalClient.setInsecure();
  onesignalClient.setTimeout(10000);
  
  if (!onesignalClient.connect(ONESIGNAL_API_URL, ONESIGNAL_API_PORT)) {
    Serial.println("[ONESIGNAL] ❌ Falha ao conectar ao servidor");
    return;
  }
  
  onesignalClient.println("POST " + String(ONESIGNAL_API_PATH) + " HTTP/1.1");
  onesignalClient.println("Host: " + String(ONESIGNAL_API_URL));
  onesignalClient.println("Content-Type: application/json; charset=utf-8");
  onesignalClient.println("Authorization: " + authHeader);
  onesignalClient.println("Content-Length: " + String(payload.length()));
  onesignalClient.println("Connection: close");
  onesignalClient.println();
  onesignalClient.println(payload);
  
  unsigned long timeout = millis();
  while (onesignalClient.available() == 0) {
    if (millis() - timeout > 10000) {
      Serial.println("[ONESIGNAL] ❌ Timeout na resposta");
      onesignalClient.stop();
      return;
    }
    delay(10);
  }
  
  String response = onesignalClient.readStringUntil('\n');
  Serial.printf("[ONESIGNAL] Resposta: %s\n", response.c_str());
  
  if (response.indexOf("200") != -1 || response.indexOf("201") != -1 || response.indexOf("202") != -1) {
    Serial.println("[ONESIGNAL] ✅ Push enviado com sucesso!");
  } else {
    Serial.println("[ONESIGNAL] ❌ Erro ao enviar push");
  }
  
  onesignalClient.stop();
}

// ============================================================
//  VERIFICAR MUDANÇA DE STATUS (COM ALERTAS)
// ============================================================
void verificarMudancaStatus(uint8_t sensorId, String novoStatus, float litros, float percentual) {
  String key = "st_" + String(sensorId);
  prefs.begin("status", true);
  String statusAnterior = prefs.getString(key.c_str(), "desconhecido");
  prefs.end();
  
  if (statusAnterior != novoStatus) {
    Serial.printf("[STATUS] Mudança detectada: %s -> %s\n", statusAnterior.c_str(), novoStatus.c_str());
    
    bool deveNotificar = false;
    String titulo = "";
    String mensagem = "";
    
    if (statusAnterior == "normal" && novoStatus == "baixo") {
      deveNotificar = true;
      titulo = "⚠️ Nível Baixo - Caixa D'Água";
      mensagem = "Sensor " + String(sensorId) + ": Caixa com nível baixo. " + 
                 String(litros, 0) + "L (" + String(percentual, 0) + "%)";
    } 
    else if (statusAnterior == "baixo" && novoStatus == "critico") {
      deveNotificar = true;
      titulo = "🚨 NÍVEL CRÍTICO - Caixa D'Água";
      mensagem = "Sensor " + String(sensorId) + ": Caixa quase vazia! " + 
                 String(litros, 0) + "L (" + String(percentual, 0) + "%)";
    }
    
    if (deveNotificar) {
      enviarOneSignal(titulo, mensagem, ONESIGNAL_DASHBOARD_URL);
    }
    
    prefs.begin("status", false);
    prefs.putString(key.c_str(), novoStatus);
    prefs.end();
    ultimoStatus[sensorId] = novoStatus;
  }
}

// ============================================================
//  LITTLEFS - FILA OFFLINE
// ============================================================
void setupLittleFS() {
  if (!LittleFS.begin(true)) {
    Serial.println("[LITTLEFS] ❌ Erro ao montar!");
    return;
  }
  Serial.println("[LITTLEFS] ✅ Montado!");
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
  Serial.println("[LITTLEFS] Processando fila offline...");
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
  Serial.printf("[LITTLEFS] %d leituras enviadas da fila\n", count);
}

// ============================================================
//  PROCESSAR MENSAGENS NRF24
// ============================================================
void processarMensagensRF24() {
  uint8_t pipe;
  while (radio.available(&pipe)) {
    rf24_message_t msg;
    radio.read(&msg, sizeof(msg));
    
    Serial.printf("\n[NRF24] 📨 Mensagem recebida no pipe %d\n", pipe);
    Serial.printf("[NRF24] Tipo: %d, Sensor: %d\n", msg.tipo, msg.sensorId);
    
    if (msg.tipo == MSG_PEDIR_CONFIG) {
      Serial.println("[NRF24] Sensor pediu configuração");
      CaixaPerfil perfil = carregarPerfil(msg.sensorId);
      imprimirPerfil(perfil);
      
      rf24_message_t resp;
      memset(&resp, 0, sizeof(resp));
      resp.tipo = MSG_RESP_CONFIG;
      resp.sensorId = msg.sensorId;
      resp.versao = 1;
      resp.config.sleepTimeSec = perfil.sleepTimeSec;
      resp.config.numLeituras  = perfil.numLeituras;
      
      enviarRespostaParaSensor(msg.sensorId, resp);
      Serial.println("[NRF24] ✅ Config enviada ao sensor\n");
      
    } else if (msg.tipo == MSG_DADOS) {
      Serial.println("[NRF24] Sensor enviou dados");
      
      CaixaPerfil perfil = carregarPerfil(msg.sensorId);
      
      float distancia = msg.dados.distanciaCm;
      float bateria   = msg.dados.tensaoBateria;
      Serial.printf("[NRF24] Leitura bruta: dist=%.2f cm, bat=%.2f V\n", distancia, bateria);
      
      float litros = calcularVolumeLitros(distancia, perfil);
      float pct    = calcularPercentual(distancia, perfil);
      String status = determinarStatus(distancia, perfil);
      
      Serial.printf("[PROCESS] ✅ Resultado: %.1f L (%.1f%%) - %s\n", litros, pct, status.c_str());
      
      enviarACKParaSensor(msg.sensorId);
      
      JsonDocument doc;
      doc["timestamp"]        = (uint32_t)getTimestamp();
      doc["sensor_id"]        = msg.sensorId;
      doc["distancia_cm"]     = distancia;
      doc["volume_litros"]    = litros;
      doc["percentual"]       = pct;
      doc["status"]           = status;
      doc["tensao_bateria_v"] = bateria;
      
      String jsonStr;
      serializeJson(doc, jsonStr);
      
      String leituraTopic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + msg.sensorId;
      if (checkWiFi() && checkMQTT()) {
        if (mqttClient.publish(leituraTopic.c_str(), jsonStr.c_str())) {
          Serial.printf("[MQTT] ✅ Publicada em %s\n", leituraTopic.c_str());
          processarFila();
        } else {
          Serial.println("[MQTT] ❌ Falha. Salvando na fila...");
          salvarLeituraNaFila(doc);
        }
      } else {
        Serial.println("[MQTT] ⚠️ Offline. Salvando na fila...");
        salvarLeituraNaFila(doc);
      }
      
      verificarMudancaStatus(msg.sensorId, status, litros, pct);
    }
  }
}

// ============================================================
//  SETUP & LOOP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println("\n\n========================================");
  Serial.println("  CONCENTRADOR v11 - ONESIGNAL DIRETO");
  Serial.println("========================================");
  
  setupLittleFS();
  setupNRF24();
  setupWiFi();
  setupMQTT();
  
  if (checkWiFi()) {
    connectMQTT();
  }
  
  Serial.println("\n[SYSTEM] ✅ Pronto! Aguardando mensagens...\n");
}

void loop() {
  checkTimeSync();
  processarMensagensRF24();
  if (checkWiFi()) checkMQTT();
  delay(10);
}
```

---

## 🔧 Configuração de Novos Sensores

### Adicionar Sensor 2

1. **No código do concentrador**, já está preparado:
```cpp
const uint8_t ENDERECOS_SENSORES[][6] = {
  "SNS01",  // Sensor 1
  "SNS02",  // Sensor 2 ← Já está aqui
  "SNS03",  // Sensor 3
};
const int NUM_SENSORES_ESPERADOS = 3;
```

2. **Enviar configuração via MQTT**:
```json
{
  "sensorId": 2,
  "formato": 2,
  "diametroSuperiorCm": 152.0,
  "diametroInferiorCm": 116.0,
  "alturaMaxCm": 97.0,
  "alturaMinCm": 31.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

3. **No Grafana**, duplicar painéis e filtrar por `sensor_id = 2`

---

## 📊 Fluxo de Execução

```
[BOOT]
  │
  ├─→ Inicializa Serial, LittleFS, NRF24, Wi-Fi, MQTT
  │
  └─→ [LOOP CONTÍNUO]
        │
        ├─→ Verifica mensagens NRF24
        │     │
        │     ├─→ MSG_PEDIR_CONFIG
        │     │     │
        │     │     ├─→ Carrega perfil do NVS
        │     │     └─→ Envia MSG_RESP_CONFIG ao sensor
        │     │
        │     └─→ MSG_DADOS
        │           │
        │           ├─→ Carrega perfil do NVS
        │           ├─→ Calcula volume (3 formatos)
        │           ├─→ Calcula percentual
        │           ├─→ Determina status
        │           ├─→ Envia ACK ao sensor
        │           │
        │           ├─→ Tenta publicar no MQTT
        │           │     │
        │           │     ├─→ Sucesso → processa fila offline
        │           │     └─→ Falha → salva no LittleFS
        │           │
        │           └─→ Verifica mudança de status
        │                 │
        │                 ├─→ normal → baixo → Alerta ⚠️
        │                 └─→ baixo → critico → Alerta 🚨
        │
        ├─→ Verifica Wi-Fi e MQTT
        │
        └─→ Aguarda 10ms e repete
```

---

## 📡 Tópicos MQTT

### Publicação (Concentrador → Broker)

| Tópico | Payload | Descrição |
|---|---|---|
| `casa/caixa_agua/leitura/1` | JSON com dados | Leitura do sensor 1 |
| `casa/caixa_agua/leitura/2` | JSON com dados | Leitura do sensor 2 |
| `casa/caixa_agua/leitura/3` | JSON com dados | Leitura do sensor 3 |
| `casa/caixa_agua/status/1` | "normal" | Status atual (retained) |

### Assinatura (Broker → Concentrador)

| Tópico | Payload | Descrição |
|---|---|---|
| `casa/caixa_agua/config/set` | JSON com config | Configuração de sensor |

---

## 🧮 Exemplos de Configuração via MQTT

### Fortlev 1000L (Cônica)

```json
{
  "sensorId": 1,
  "formato": 2,
  "diametroSuperiorCm": 152.0,
  "diametroInferiorCm": 116.0,
  "alturaMaxCm": 97.0,
  "alturaMinCm": 31.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

### Caixa Retangular (Alvenaria)

```json
{
  "sensorId": 2,
  "formato": 0,
  "larguraCm": 200.0,
  "comprimentoCm": 150.0,
  "alturaMaxCm": 180.0,
  "alturaMinCm": 30.0,
  "sleepTimeSec": 600,
  "numLeituras": 10
}
```

### Cilindro Perfeito

```json
{
  "sensorId": 3,
  "formato": 1,
  "diametroSuperiorCm": 100.0,
  "alturaMaxCm": 150.0,
  "alturaMinCm": 20.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

---

## 💾 Estrutura do NVS

### Namespace: "caixas"

| Chave | Tipo | Descrição |
|---|---|---|
| `s1` | String (JSON) | Perfil do sensor 1 |
| `s2` | String (JSON) | Perfil do sensor 2 |
| `s3` | String (JSON) | Perfil do sensor 3 |

**Exemplo de conteúdo de `s1`:**
```json
{
  "sensorId": 1,
  "formato": 2,
  "larguraCm": 100.0,
  "comprimentoCm": 100.0,
  "diametroSuperiorCm": 152.0,
  "diametroInferiorCm": 116.0,
  "alturaMaxCm": 97.0,
  "alturaMinCm": 31.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

### Namespace: "status"

| Chave | Tipo | Descrição |
|---|---|---|
| `st_1` | String | Último status do sensor 1 |
| `st_2` | String | Último status do sensor 2 |
| `st_3` | String | Último status do sensor 3 |

**Valores possíveis:** "cheia", "normal", "baixo", "critico", "desconhecido"

---

## 📁 Estrutura do LittleFS

### Arquivo: `/queue.jsonl`

Formato JSONL (uma mensagem JSON por linha):

```jsonl
{"timestamp":1784179351,"sensor_id":1,"distancia_cm":48.16,"volume_litros":682.5,"percentual":74.0,"status":"normal","tensao_bateria_v":3.85}
{"timestamp":1784179366,"sensor_id":1,"distancia_cm":47.89,"volume_litros":685.2,"percentual":74.5,"status":"normal","tensao_bateria_v":3.84}
{"timestamp":1784179381,"sensor_id":2,"distancia_cm":55.23,"volume_litros":537.8,"percentual":63.6,"status":"normal","tensao_bateria_v":3.92}
```

**Características:**
- Criado automaticamente quando MQTT está offline
- Processado e apagado quando volta online
- Persiste entre reboots

---

## 🔔 Sistema de Alertas Inteligentes

### Lógica de Notificação

| Transição | Alerta? | Tipo | Mensagem |
|---|---|---|---|
| cheia → normal | ❌ Não | - | Nível ainda está bom |
| normal → baixo | ✅ Sim | ⚠️ | "Caixa com nível baixo" |
| baixo → critico | ✅ Sim | 🚨 | "Caixa quase vazia!" |
| critico → baixo | ❌ Não | - | Nível subindo (enchendo) |
| baixo → normal | ❌ Não | - | Nível subindo (enchendo) |
| normal → cheia | ❌ Não | - | Nível subindo (enchendo) |

### Por que apenas na descida?

- ✅ Evita alertas desnecessários quando a caixa está enchendo
- ✅ Foca no problema real: falta de água
- ✅ Reduz fadiga de alertas
- ✅ Notifica apenas quando ação é necessária

---

## 🐛 Troubleshooting Específico do Concentrador

### Problema: Volume negativo ou muito alto

**Sintoma:** `volume_litros: -408` ou `1800` em caixa de 1000L

**Causa:** Configuração não foi salva no NVS

**Solução:**
1. Enviar JSON de configuração via MQTT
2. Verificar logs: `[NVS] ✅ Perfil salvo com sucesso`
3. Se aparecer `[NVS] ⚠️ Perfil NÃO encontrado`, a config não foi salva
4. Reiniciar o concentrador

### Problema: NRF24 não recebe mensagens

**Sintoma:** Nenhum log de `[NRF24] 📨 Mensagem recebida`

**Soluções:**
1. Verificar capacitor 100µF do NRF24
2. Verificar endereços (5 bytes)
3. Verificar canal (76)
4. Verificar se sensores estão enviando
5. Aproximar dispositivos para teste

### Problema: MQTT não conecta

**Sintoma:** `[MQTT] FALHA!` ou `rc=5`

**Soluções:**
1. Verificar credenciais no `secrets.h`
2. Verificar se Wi-Fi está conectado
3. Verificar se broker está acessível
4. Testar com MQTT Explorer

### Problema: Fila offline não processa

**Sintoma:** Mensagens ficam presas no LittleFS

**Soluções:**
1. Verificar se Wi-Fi está conectado
2. Verificar se MQTT está conectado
3. Verificar espaço no LittleFS
4. Limpar fila manualmente: `LittleFS.remove("/queue.jsonl")`

### Problema: OneSignal não envia push

**Sintoma:** `[ONESIGNAL] ❌ Erro ao enviar push`

**Soluções:**
1. Verificar credenciais no `secrets.h`
2. Verificar se há dispositivos inscritos
3. Verificar resposta HTTP no Serial
4. Testar push manual no painel do OneSignal

---

## 📊 Métricas de Desempenho

### Consumo de Memória

| Componente | RAM | Flash |
|---|---|---|
| Código base | ~30 KB | ~250 KB |
| NRF24L01+ | ~5 KB | ~20 KB |
| MQTT + TLS | ~25 KB | ~80 KB |
| ArduinoJson | ~10 KB | ~30 KB |
| LittleFS | ~5 KB | ~15 KB |
| **Total** | **~75 KB** | **~395 KB** |

### Tempo de Execução

| Operação | Tempo |
|---|---|
| Setup completo | ~3-5 segundos |
| Receber mensagem NRF24 | ~5 ms |
| Calcular volume | ~1 ms |
| Publicar MQTT | ~100-500 ms (depende da internet) |
| Processar fila (10 msgs) | ~1-2 segundos |
| Loop principal | ~10 ms (idle) |

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns