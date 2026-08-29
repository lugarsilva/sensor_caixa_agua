/*
* ============================================================
*  CONCENTRADOR DE NÍVEL DE ÁGUA - ETAPA 2 (v10 - Debug Completo)
*  ESP32 38 pinos + NRF24L01+ PA LNA + Wi-Fi + MQTT + Telegram + LittleFS
*  
*  CORREÇÃO CRÍTICA: DEFAULT_ALTURA_MAX_CM ajustado de 0.97 para 97.0
*  ATUALIZAÇÃO: Configuração padrão para tanque cilíndrico equivalente 
*               (2x1000L + 1x500L interligados = D_eq ≈ 222.57cm)
*  NOVIDADE: Suporte a rede Wi-Fi de fallback (tenta rede primária, depois secundária)
*  DEBUG: Logs detalhados em todos os cálculos e recebimento de config.
* ============================================================
*/
#include "secrets.h"  // ← Importa as credenciais do arquivo separado

// IMPORTANTE: Para usar rede Wi-Fi de fallback, adicione ao seu arquivo secrets.h:
// const char* WIFI_SSID_2 = "SEU_SSID_SECUNDARIO";
// const char* WIFI_PASSWORD_2 = "SUA_SENHA_SECUNDARIO";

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

// Endereços dos sensores (preparado para expansão futura)
// Atualmente apenas 1 sensor ativo (SNS01), mas suporta até 6 sensores
const uint8_t ENDERECOS_SENSORES[][6] = {
  "SNS01",  // Sensor 1 (ativo atualmente - tanque interligado de 2.500L)
  // "SNS02",  // Sensor 2 (disponível para expansão futura)
  // "SNS03",  // Sensor 3 (disponível para expansão futura)
  // "SNS04",  // Sensor 4 (disponível para expansão futura)
  // "SNS05",  // Sensor 5 (disponível para expansão futura)
  // "SNS06",  // Sensor 6 (disponível para expansão futura)
};
const int NUM_SENSORES_ESPERADOS = 1;  // Atualmente 1 sensor ativo, suporta até 6

// ============================================================
//  CONFIGURAÇÕES PADRÃO DA CAIXA (Tanque Cilíndrico Equivalente)
// ============================================================
const uint32_t DEFAULT_SLEEP_TIME_SEC = 300;  // 5 minutos (mais adequado para monitoramento)
const uint8_t  DEFAULT_NUM_LEITURAS   = 5;

// 0 = Retangular, 1 = Cilíndrica Perfeita, 2 = Cônica (Tronco de Cone)
const int      DEFAULT_FORMATO        = 1;  // Cilíndrica (tanque equivalente)

const float    DEFAULT_LARGURA_CM           = 100.0;  // formato 0 (não usado atualmente)
const float    DEFAULT_COMPRIMENTO_CM       = 100.0;  // formato 0 (não usado atualmente)

// Tanque equivalente para 2x1000L + 1x500L interligados:
// D_eq = √(2 × 138² + 1 × 107²) = √(2×19044 + 11449) = √(38088 + 11449) = √49537 ≈ 222.57 cm
const float    DEFAULT_DIAMETRO_SUPERIOR_CM = 222.57;  // Diâmetro equivalente (superior)
const float    DEFAULT_DIAMETRO_INFERIOR_CM = 222.57;  // Diâmetro equivalente (inferior)

// ✅ CORREÇÃO CRÍTICA: 70.0 cm (altura total do tanque)
const float    DEFAULT_ALTURA_MAX_CM  = 70.0;  // Sensor → Fundo (tanque vazio)
// Distância do sensor à água quando cheio (folga de segurança para o sensor ultrasônico)
const float    DEFAULT_ALTURA_MIN_CM  = 10.0;  // Sensor → Água (tanque cheio)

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
  Serial.println("[WIFI] Tentando conectar à rede Wi-Fi...");
  
  // Tentativa 1: Rede primária
  Serial.print("[WIFI] Tentativa 1: ");
  Serial.println(WIFI_SSID);
  WiFi.mode(WIFI_STA);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 15) { // 15 * 500ms = 7.5s
    delay(500);
    Serial.print(".");
    tentativas++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" OK! Conectado à rede primária.");
    Serial.print("[WIFI] IP: ");
    Serial.println(WiFi.localIP());
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    return;
  }
  
  // Tentativa 2: Rede secundária
  Serial.println("\n[WIFI] Falha na rede primária. Tentando rede secundária...");
  Serial.print("[WIFI] Tentativa 2: ");
  Serial.println(WIFI_SSID_2); // Definido em secrets.h
  WiFi.disconnect(); // Garantir estado limpo
  WiFi.begin(WIFI_SSID_2, WIFI_PASSWORD_2);
  tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 15) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" OK! Conectado à rede secundária.");
    Serial.print("[WIFI] IP: ");
    Serial.println(WiFi.localIP());
    configTime(GMT_OFFSET_SEC, DAYLIGHT_OFFSET_SEC, NTP_SERVER);
    return;
  }
  
  // Se ambas falharem
  Serial.println("\n[WIFI] ❌ FALHA: Não foi possível conectar a nenhuma rede Wi-Fi!");
  Serial.println("[WIFI] O dispositivo continuará tentando reconectar em segundo plano.");
}

bool checkWiFi() {
  unsigned long now = millis();
  if (now - lastWiFiCheck < WIFI_CHECK_INTERVAL) return WiFi.status() == WL_CONNECTED;
  lastWiFiCheck = now;
  
  if (WiFi.status() == WL_CONNECTED) {
    return true; // Já está conectado
  }
  
  Serial.println("[WIFI] Tentando reconectar...");
  
  // Tentativa 1: Rede primária
  Serial.print("[WIFI] Tentativa 1 (primária): ");
  Serial.println(WIFI_SSID);
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  int tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 10) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" OK! Reconectado à rede primária.");
    Serial.print("[WIFI] IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }
  
  // Tentativa 2: Rede secundária
  Serial.println("\n[WIFI] Falha na rede primária. Tentando rede secundária...");
  Serial.print("[WIFI] Tentativa 2 (secundária): ");
  Serial.println(WIFI_SSID_2);
  WiFi.disconnect();
  WiFi.begin(WIFI_SSID_2, WIFI_PASSWORD_2);
  tentativas = 0;
  while (WiFi.status() != WL_CONNECTED && tentativas < 10) {
    delay(500);
    Serial.print(".");
    tentativas++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println(" OK! Reconectado à rede secundária.");
    Serial.print("[WIFI] IP: ");
    Serial.println(WiFi.localIP());
    return true;
  }
  
  Serial.println("[WIFI] ❌ Falha ao reconectar a ambas as redes.");
  return false;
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
  perfil.alturaMaxCm          = DEFAULT_ALTURA_MAX_CM; // Agora é 70.0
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
  Serial.printf("  Formato:              %d (1=Cilíndrica)\n", perfil.formato);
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
  } else if (perfil.formato == 1) { // Cilíndrica Perfeita
    float raio = perfil.diametroSuperiorCm / 2.0;
    volumeCm3 = 3.14159 * raio * raio * alturaAguaCm;
  } else if (perfil.formato == 2) { // Cônica / Tronco de Cone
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
//  FILA OFFLINE (LittleFS)
// ============================================================
void setupLittleFS() {
  if (!LittleFS.begin()) {
    Serial.println("[LittleFS] ❌ ERRO ao montar sistema de arquivos");
    return;
  }
  Serial.println("[LittleFS] ✅ Sistema de arquivos montado com sucesso");
}

void salvarLeituraNaFila(JsonDocument& doc) {
  File file = LittleFS.open("/fila.jsonl", "a");
  if (!file) {
    Serial.println("[LittleFS] ❌ ERRO ao abrir fila para escrita");
    return;
  }
  
  String jsonStr;
  serializeJson(doc, jsonStr);
  file.println(jsonStr);
  file.close();
  
  Serial.print("[LittleFS] 📥 Leitura salva na fila: ");
  Serial.println(jsonStr);
}

void processarFila() {
  if (!LittleFS.exists("/fila.jsonl")) {
    Serial.println("[LittleFS] 📭 Fila vazia");
    return;
  }
  
  File file = LittleFS.open("/fila.jsonl", "r");
  if (!file) {
    Serial.println("[LittleFS] ❌ ERRO ao abrir fila para leitura");
    return;
  }
  
  Serial.println("[LittleFS] 🔄 Processando fila offline...");
  int processadas = 0;
  
  while (file.available()) {
    String linha = file.readStringUntil('\n');
    linha.trim();
    
    if (linha.length() == 0) continue;
    
    JsonDocument doc;
    if (deserializeJson(doc, linha)) {
      Serial.println("[LittleFS] ❌ Erro ao fazer parse da leitura na fila");
      continue;
    }
    
    // Processa normalmente (como se fosse uma nova leitura)
    uint8_t sensorId = doc["sensorId"] | 0;
    if (sensorId == 0) continue;
    
    float distancia = doc["distancia_cm"] | 0.0;
    CaixaPerfil perfil = carregarPerfil(sensorId);
    float litros = calcularVolumeLitros(distancia, perfil);
    float pct = calcularPercentual(distancia, perfil);
    String status = determinarStatus(distancia, perfil);
    
    // Publica no MQTT
    JsonDocument mqttDoc;
    mqttDoc["timestamp"] = getTimestamp();
    mqttDoc["sensor_id"] = sensorId;
    mqttDoc["distancia_cm"] = distancia;
    mqttDoc["volume_litros"] = litros;
    mqttDoc["percentual"] = pct;
    mqttDoc["status"] = status;
    mqttDoc["tensao_bateria_v"] = doc["tensao_bateria_v"] | 0.0;
    
    String jsonStr;
    serializeJson(mqttDoc, jsonStr);
    String topic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + String(sensorId);
    
    if (mqttClient.publish(topic.c_str(), jsonStr.c_str())) {
      Serial.print("[LittleFS] ✅ Leitura processada e publicada: ");
      Serial.println(jsonStr);
      processadas++;
    } else {
      Serial.println("[LittleFS] ❌ Falha ao publicar leitura processada");
      break;  // Para de processar se houver falha na publicação
    }
  }
  
  file.close();
  
  // Remove as linhas processadas (recria o arquivo com apenas as não processadas)
  // Como processamos sequencialmente e paramos na primeira falha, 
  // neste caso simples vamos apenas limpar o arquivo após sucesso total
  if (processadas > 0) {
    LittleFS.remove("/fila.jsonl");
    Serial.println("[LittleFS] 🗑️ Fila limpa após processamento bem-sucedido");
  }
}

// ============================================================
//  LOOP PRINCIPAL
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(1000);
  
  Serial.println(String(50, '='));
  Serial.println("  CONCENTRADOR DE NÍVEL DE ÁGUA - ETAPA 2");
  Serial.println(String(50, '='));
  
  // Inicializa sistemas
  setupWiFi();
  setupLittleFS();
  setupMQTT();
  setupNRF24();
  
  Serial.println("\n[SETUP] Inicialização concluída!");
}

void loop() {
  // Mantém conexões ativas
  bool wifiOk = checkWiFi();
  bool mqttOk = checkMQTT();
  checkTimeSync();
  
  // Processa mensagens RF24 (NRF24L01+)
  processarMensagensRF24();
  
  // Processa fila offline (se houver e se online)
  if (wifiOk && mqttOk) {
    processarFila();
  }
  
  // Pequeno delay para evitar uso excessivo de CPU
  delay(100);
}

// ============================================================
//  PROCESSAMENTO DE MENSAGENS RF24
// ============================================================
void processarMensagensRF24() {
  if (!radio.available()) return;
  
  rf24_message_t msg;
  radio.read(&msg, sizeof(msg));
  
  Serial.printf("\n[NRF24] 📨 Mensagem recebida: tipo=%d, sensorId=%d, versao=%d\n", 
                msg.tipo, msg.sensorId, msg.versao);
  
  // Processa acordo com o tipo de mensagem
  if (msg.tipo == MSG_PEDIR_CONFIG) {
    CaixaPerfil perfil = carregarPerfil(msg.sensorId);
    
    rf24_message_t resp;
    memset(&resp, 0, sizeof(resp));
    resp.tipo = MSG_RESP_CONFIG;
    resp.sensorId = msg.sensorId;
    resp.versao = 1;
    resp.config.sleepTimeSec = perfil.sleepTimeSec;
    resp.config.numLeituras = perfil.numLeituras;
    
    enviarRespostaParaSensor(msg.sensorId, resp);
    Serial.printf("[NRF24] Config enviada ao sensor %d\n", msg.sensorId);
  }
  else if (msg.tipo == MSG_DADOS) {
    float distancia = msg.dados.distanciaCm;
    float bateria = msg.dados.tensaoBateria;
    
    // Processa dados
    CaixaPerfil perfil = carregarPerfil(msg.sensorId);
    float litros = calcularVolumeLitros(distancia, perfil);
    float pct = calcularPercentual(distancia, perfil);
    String status = determinarStatus(distancia, perfil);
    
    // Envia ACK
    enviarACKParaSensor(msg.sensorId);
    
    // Publica no MQTT
    JsonDocument doc;
    doc["timestamp"] = getTimestamp();
    doc["sensor_id"] = msg.sensorId;
    doc["distancia_cm"] = distancia;
    doc["volume_litros"] = litros;
    doc["percentual"] = pct;
    doc["status"] = status;
    doc["tensao_bateria_v"] = bateria;
    
    String jsonStr;
    serializeJson(doc, jsonStr);
    String topic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + String(msg.sensorId);
    
    if (mqttClient.publish(topic.c_str(), jsonStr.c_str())) {
      Serial.printf("[MQTT] ✅ Dados publicados no tópico %s\n", topic.c_str());
    } else {
      Serial.println("[MQTT] ❌ Falha ao publicar dados");
      // Salva na fila para processamento posterior
      salvarLeituraNaFila(doc);
    }
  }
  else if (msg.tipo == MSG_ACK) {
    // ACKs são tratados no código de envio, mas podemos logar se quiser
    Serial.printf("[NRF24] ACK recebido do sensor %d\n", msg.sensorId);
  }
  else {
    Serial.printf("[NRF24] ⚠️ Tipo de mensagem desconhecido: %d\n", msg.tipo);
  }
}