/*
* ============================================================
*  CONCENTRADOR DE NÍVEL DE ÁGUA - ETAPA 2 (v10 - Debug Completo)
*  ESP32 38 pinos + NRF24L01+ PA LNA + Wi-Fi + MQTT + Telegram + LittleFS
*  
*  CORREÇÃO CRÍTICA: DEFAULT_ALTURA_MAX_CM ajustado de 0.97 para 97.0
*  DEBUG: Logs detalhados em todos os cálculos e recebimento de config.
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
#define NRF24_CE_PIN   5
#define NRF24_CSN_PIN  4
const uint8_t NRF24_CHANNEL = 76;

const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";
const uint8_t ENDERECOS_SENSORES[][6] = { "SNS01", "SNS02", "SNS03" };
const int NUM_SENSORES_ESPERADOS = 3;

// ============================================================
//  CONFIGURAÇÕES PADRÃO DA CAIXA (Fortlev 1000L)
// ============================================================
const uint32_t DEFAULT_SLEEP_TIME_SEC = 15;
const uint8_t  DEFAULT_NUM_LEITURAS   = 5;

// 0 = Retangular, 1 = Cilíndrica Perfeita, 2 = Cônica (Tronco de Cone)
const int      DEFAULT_FORMATO        = 2; 

const float    DEFAULT_LARGURA_CM           = 100.0;  // formato 0
const float    DEFAULT_COMPRIMENTO_CM       = 100.0;  // formato 0
const float    DEFAULT_DIAMETRO_SUPERIOR_CM = 152.0;  // Boca da caixa (mais larga)
const float    DEFAULT_DIAMETRO_INFERIOR_CM = 116.0;  // Base da caixa (mais estreita)

// ✅ CORREÇÃO CRÍTICA: 97.0 cm (não 0.97)
const float    DEFAULT_ALTURA_MAX_CM  = 97.0;  // Sensor → Fundo (caixa vazia)
const float    DEFAULT_ALTURA_MIN_CM  = 31.0;  // Sensor → Água (caixa cheia, com folga da boia)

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
void imprimirPerfil(const CaixaPerfil &perfil); // NOVO: Debug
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

unsigned long getTimestamp() {
  time_t now = time(nullptr);
  return (now < 100000) ? (millis() / 1000) : (unsigned long)now;
}

void checkTimeSync() {
  if (!timeSynced && time(nullptr) > 100000) {
    timeSynced = true;
    Serial.println("[NTP] ✅ Tempo sincronizado!");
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

void setupNRF24() {
  Serial.println("[NRF24] Inicializando...");
  if (!radio.begin()) {
    Serial.println("[NRF24] ❌ ERRO! Hardware não encontrado. Verifique a fiação e o capacitor.");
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
  perfil.alturaMaxCm          = DEFAULT_ALTURA_MAX_CM; // Agora é 97.0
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
    } else {
      Serial.println("[NVS] ❌ Erro ao ler JSON do NVS!");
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

// ✅ NOVO: Função para imprimir o perfil no Serial (Debug)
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
//  CÁLCULOS (COM DEBUG COMPLETO)
// ============================================================
float calcularVolumeLitros(float distanciaCm, const CaixaPerfil &perfil) {
  Serial.printf("  [CALC] Entrada: distancia=%.2f cm\n", distanciaCm);
  
  float alturaAguaCm = perfil.alturaMaxCm - distanciaCm;
  Serial.printf("  [CALC] alturaAguaCm (bruta) = %.2f - %.2f = %.2f cm\n", 
                perfil.alturaMaxCm, distanciaCm, alturaAguaCm);
  
  if (alturaAguaCm < 0) {
    Serial.printf("  [CALC] ⚠️ alturaAguaCm negativa! Truncando para 0\n");
    alturaAguaCm = 0;
  }
  
  float alturaUtil = perfil.alturaMaxCm - perfil.alturaMinCm;
  Serial.printf("  [CALC] alturaUtil = %.2f - %.2f = %.2f cm\n", 
                perfil.alturaMaxCm, perfil.alturaMinCm, alturaUtil);
  
  if (alturaUtil <= 0) {
    Serial.println("  [CALC] ❌ ERRO CRÍTICO: alturaUtil é zero ou negativo!");
    return 0;
  }
  
  if (alturaAguaCm > alturaUtil) {
    Serial.printf("  [CALC] ⚠️ alturaAguaCm > alturaUtil! Truncando para %.2f\n", alturaUtil);
    alturaAguaCm = alturaUtil;
  }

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
    
    Serial.printf("  [CALC] Cônico: r_inf=%.2f, r_sup=%.2f, r_agua=%.2f\n", r_inf, r_sup, r_agua);
    
    volumeCm3 = (3.14159 * alturaAguaCm / 3.0) * 
                ( (r_inf * r_inf) + (r_inf * r_agua) + (r_agua * r_agua) );
  }

  float volumeLitros = volumeCm3 / 1000.0;
  Serial.printf("  [CALC] Volume final: %.2f litros\n", volumeLitros);
  
  return volumeLitros;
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
//  TELEGRAM E ALERTAS
// ============================================================
void enviarTelegram(String mensagem) {
  if (!checkWiFi()) return;
  Serial.println("[TELEGRAM] Enviando alerta...");
  telegramBot.sendMessage(TELEGRAM_CHAT_ID, mensagem, "");
}

void verificarMudancaStatus(uint8_t sensorId, String novoStatus, float litros) {
  String key = "st_" + String(sensorId);
  prefs.begin("status", true);
  String statusAnterior = prefs.getString(key.c_str(), "desconhecido");
  prefs.end();
  
  if (statusAnterior != novoStatus) {
    Serial.printf("[STATUS] Mudança detectada: %s -> %s\n", statusAnterior.c_str(), novoStatus.c_str());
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
    } else {
      Serial.println("[STATUS] Transição sem alerta (nível subindo ou estável)");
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
//  PROCESSAR MENSAGENS (COM DEBUG COMPLETO)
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
      Serial.println("[NRF24] Perfil carregado para cálculo:");
      imprimirPerfil(perfil);
      
      float distancia = msg.dados.distanciaCm;
      float bateria   = msg.dados.tensaoBateria;
      Serial.printf("[NRF24] Leitura bruta: dist=%.2f cm, bat=%.2f V\n", distancia, bateria);
      
      float litros = calcularVolumeLitros(distancia, perfil);
      float pct    = calcularPercentual(distancia, perfil);
      String status = determinarStatus(distancia, perfil);
      
      Serial.printf("[PROCESS] ✅ Resultado final: %.1f L (%.1f%%) - %s\n", litros, pct, status.c_str());
      
      enviarACKParaSensor(msg.sensorId);
      
      JsonDocument doc;
      doc["timestamp"]        = getTimestamp();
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
          Serial.println("[MQTT] ❌ Falha na publicação. Salvando na fila...");
          salvarLeituraNaFila(doc);
        }
      } else {
        Serial.println("[MQTT] ⚠️ Offline. Salvando na fila...");
        salvarLeituraNaFila(doc);
      }
      
      verificarMudancaStatus(msg.sensorId, status, litros);
      
      // if (mqttClient.connected()) {
      //   String statusTopic = String(MQTT_TOPIC_STATUS) + "/" + String(msg.sensorId);
      //   mqttClient.publish(statusTopic.c_str(), status.c_str(), true);
      // }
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
  Serial.println("  CONCENTRADOR v10 - DEBUG COMPLETO");
  Serial.println("  Correção: alturaMaxCm = 97.0");
  Serial.println("========================================");
  
  setupLittleFS();
  setupNRF24();
  setupWiFi();
  setupMQTT();
  
  if (checkWiFi()) {
    connectMQTT();
  }
  
  Serial.println("\n[SYSTEM] ✅ Pronto! Aguardando mensagens do sensor...\n");
}

void loop() {
  checkTimeSync();
  processarMensagensRF24();
  if (checkWiFi()) checkMQTT();
  delay(10);
}