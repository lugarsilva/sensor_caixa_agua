/*
* ============================================================
*  SENSOR DE NÍVEL DE ÁGUA - ETAPA 1 (v12 - ESP32 38 pinos + NRF24L01+)
*  ESP32 38 pinos + JSN-SR04M + NRF24L01+ PA LNA + Deep Sleep + NVS
*  
*  PINAGEM NRF24L01+ (Hardware SPI):
*    CE   → GPIO 4
*    CSN  → GPIO 5
*    SCK  → GPIO 18 (Hardware SPI padrão)
*    MOSI → GPIO 23 (Hardware SPI padrão)
*    MISO → GPIO 19 (Hardware SPI padrão)
*    VCC  → 3.3V (com capacitor 47-100µF!)
*    GND  → GND
*  
*  PINAGEM JSN-SR04M:
*    VCC  → 5V
*    GND  → GND
*    TRIG → GPIO 26
*    ECHO → R 4.7kΩ → GPIO 25 → R 9.4kΩ → GND
*  
*  BIBLIOTECA NECESSÁRIA:
*    - RF24 (por TMRh20) - instalar via Library Manager
* ============================================================
*/
#include <SPI.h>
#include <RF24.h>
#include <Preferences.h>

// ============================================================
//  CONFIGURAÇÕES DE HARDWARE
// ============================================================
#define NRF24_CE_PIN   4
#define NRF24_CSN_PIN  5
// Hardware SPI usa pinos padrão do ESP32: SCK=18, MOSI=23, MISO=19

const int PIN_TRIG = 26;
const int PIN_ECHO = 25;
const int PIN_LED = 2;
const int PIN_BAT_ADC = 34;

// ============================================================
//  CONFIGURAÇÕES DE COMUNICAÇÃO
// ============================================================
const uint8_t NRF24_CHANNEL = 76;  // Canal fixo (independente do Wi-Fi)

// Endereços (5 bytes cada)
const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";
const uint8_t ENDERECO_ESTE_SENSOR[]  = "SNS01";  // ← MUDE para SNS02, SNS03 nos outros sensores

// ============================================================
//  CONFIGURAÇÕES DE OPERAÇÃO
// ============================================================
const unsigned long CONFIG_TIMEOUT_MS = 1000;
const unsigned long SEND_TIMEOUT_MS   = 1500;
const int MAX_TENTATIVAS_TX = 3;

const int MIN_LEITURAS = 1;
const int MAX_LEITURAS = 20;
const unsigned long PULSE_TIMEOUT_US = 30000;

// ============================================================
//  PROTOCOLO DE COMUNICAÇÃO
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

// ============================================================
//  NVS - Configurações do Sensor
// ============================================================
struct SensorConfig {
  uint32_t sleepTimeSec = 10;   // 10s para testes
  uint8_t  numLeituras  = 5;
  uint8_t  sensorId     = 1;    // ← AJUSTE: 1, 2 ou 3 conforme o sensor
};

// ============================================================
//  VARIÁVEIS GLOBAIS
// ============================================================
Preferences prefs;
RTC_DATA_ATTR uint32_t bootCount = 0;

// ⭐ Hardware SPI (apenas CE e CSN)
RF24 radio(NRF24_CE_PIN, NRF24_CSN_PIN);

// ============================================================
//  FUNÇÕES AUXILIARES
// ============================================================
void printEndereco(const uint8_t *endereco) {
  for (int i = 0; i < 5; i++) {
    Serial.print((char)endereco[i]);
  }
  Serial.println();
}

bool enviarMensagem(const rf24_message_t &msg) {
  radio.stopListening();
  radio.openWritingPipe(ENDERECO_CONCENTRADOR);
  
  bool ok = radio.write(&msg, sizeof(msg));
  return ok;
}

bool aguardarResposta(rf24_message_t &resp, unsigned long timeoutMs) {
  radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
  radio.startListening();
  
  unsigned long start = millis();
  while (millis() - start < timeoutMs) {
    if (radio.available()) {
      radio.read(&resp, sizeof(resp));
      radio.stopListening();
      return true;
    }
    delay(5);
  }
  
  radio.stopListening();
  return false;
}

// ============================================================
//  SENSOR ULTRASSÔNICO
// ============================================================
float lerDistanciaCm() {
  digitalWrite(PIN_TRIG, LOW);
  delayMicroseconds(2);
  digitalWrite(PIN_TRIG, HIGH);
  delayMicroseconds(10);
  digitalWrite(PIN_TRIG, LOW);
  
  long duracao = pulseIn(PIN_ECHO, HIGH, PULSE_TIMEOUT_US);
  if (duracao == 0) return -1.0;
  
  return (duracao * 0.034) / 2.0;
}

float lerDistanciaComFiltro(int numLeituras) {
  float leituras[numLeituras];
  int validas = 0;
  
  Serial.printf("[SENSOR] Iniciando %d leituras...\n", numLeituras);
  for (int i = 0; i < numLeituras; i++) {
    float d = lerDistanciaCm();
    Serial.printf("  Leitura %d: %.1f cm\n", i + 1, d);
    if (d > 0 && d < 500) {
      leituras[validas++] = d;
    }
    delay(60);
  }
  
  if (validas == 0) {
    Serial.println("[SENSOR] ERRO: Todas as leituras falharam!");
    return -1.0;
  }
  
  // Ordena para descartar outliers
  for (int i = 0; i < validas - 1; i++) {
    for (int j = i + 1; j < validas; j++) {
      if (leituras[j] < leituras[i]) {
        float temp = leituras[i];
        leituras[i] = leituras[j];
        leituras[j] = temp;
      }
    }
  }
  
  // Descarta maior e menor se tiver 3+ leituras válidas
  int inicio = 0, fim = validas;
  if (validas >= 3) {
    inicio = 1;
    fim = validas - 1;
  }
  
  float soma = 0;
  int count = 0;
  for (int i = inicio; i < fim; i++) {
    soma += leituras[i];
    count++;
  }
  
  float media = soma / count;
  Serial.printf("[SENSOR] Média final: %.1f cm (de %d leituras válidas)\n", media, count);
  return media;
}

float lerTensaoBateria() {
  if (PIN_BAT_ADC == 0) return 0.0;
  int raw = analogRead(PIN_BAT_ADC);
  return (raw / 4095.0) * 3.3 * 2.0;
}

// ============================================================
//  NVS - Funções
// ============================================================
SensorConfig carregarConfig() {
  SensorConfig cfg;
  prefs.begin("sensor", true);
  cfg.sleepTimeSec = prefs.getULong("sleepSec", cfg.sleepTimeSec);
  cfg.numLeituras  = prefs.getUChar("numLeit", cfg.numLeituras);
  cfg.sensorId     = prefs.getUChar("sensorId", cfg.sensorId);
  prefs.end();
  return cfg;
}

void salvarConfig(const SensorConfig &cfg) {
  prefs.begin("sensor", false);
  prefs.putULong("sleepSec", cfg.sleepTimeSec);
  prefs.putUChar("numLeit", cfg.numLeituras);
  prefs.putUChar("sensorId", cfg.sensorId);
  prefs.end();
}

void imprimirConfig(const SensorConfig &cfg) {
  Serial.println("=== Configurações Atuais ===");
  Serial.printf("  Sensor ID:      %d\n", cfg.sensorId);
  Serial.printf("  Sleep:          %u segundos\n", cfg.sleepTimeSec);
  Serial.printf("  Num. Leituras:  %d\n", cfg.numLeituras);
  Serial.printf("  Canal NRF24:    %d\n", NRF24_CHANNEL);
  Serial.print  ("  End. Sensor:    "); printEndereco(ENDERECO_ESTE_SENSOR);
  Serial.print  ("  End. Concent.:  "); printEndereco(ENDERECO_CONCENTRADOR);
  Serial.println("============================");
}

// ============================================================
//  DEEP SLEEP
// ============================================================
void entrarDeepSleep(uint32_t segundos) {
  Serial.printf("[SLEEP] Entrando em Deep Sleep por %u segundos...\n", segundos);
  Serial.flush();
  digitalWrite(PIN_LED, LOW);
  
  // Desliga o NRF24 para economizar energia
  radio.powerDown();
  
  esp_sleep_enable_timer_wakeup((uint64_t)segundos * 1000000ULL);
  esp_deep_sleep_start();
}

// ============================================================
//  SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  Serial.println("\n\n========== SENSOR ACORDOU (NRF24) ==========");
  bootCount++;
  Serial.printf("[BOOT] Contagem: %u\n", bootCount);
  
  pinMode(PIN_LED, OUTPUT);
  digitalWrite(PIN_LED, HIGH);
  pinMode(PIN_TRIG, OUTPUT);
  pinMode(PIN_ECHO, INPUT);
  digitalWrite(PIN_TRIG, LOW);
  
  // ---- Carregar config do NVS ----
  SensorConfig cfg = carregarConfig();
  
  if (cfg.numLeituras < MIN_LEITURAS || cfg.numLeituras > MAX_LEITURAS) {
    Serial.printf("[CONFIG] numLeituras fora da faixa. Resetando para 5.\n");
    cfg.numLeituras = 5;
    salvarConfig(cfg);
  }
  imprimirConfig(cfg);
  
  // ---- Inicializar NRF24L01+ ----
  Serial.println("[NRF24] Inicializando com Hardware SPI...");
  Serial.printf("[NRF24] CE=%d, CSN=%d\n", NRF24_CE_PIN, NRF24_CSN_PIN);
  Serial.println("[NRF24] SCK=18, MOSI=23, MISO=19 (Hardware SPI padrão)");
  
  if (!radio.begin()) {
    Serial.println("[NRF24] ❌ ERRO ao inicializar! Hardware não encontrado.");
    Serial.println("[NRF24] Verifique:");
    Serial.println("  - Fiação (CE, CSN, SCK, MOSI, MISO, VCC, GND)");
    Serial.println("  - Capacitor 47-100µF entre VCC e GND");
    Serial.println("  - Alimentação 3.3V estável");
    entrarDeepSleep(cfg.sleepTimeSec);
  }
  
  radio.setChannel(NRF24_CHANNEL);
  radio.setPALevel(RF24_PA_HIGH);
  radio.setDataRate(RF24_250KBPS);
  radio.setAutoAck(true);
  radio.setRetries(5, 15);
  radio.setCRCLength(RF24_CRC_16);
  radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
  
  Serial.printf("[NRF24] ✅ Inicializado no canal %d\n", NRF24_CHANNEL);
  
  // ==========================================================
  //  FASE 1: Pedir configuração ao concentrador (FAIL-FAST)
  // ==========================================================
  Serial.println("[CONFIG] Solicitando configuração ao concentrador...");
  rf24_message_t pedido;
  memset(&pedido, 0, sizeof(pedido));
  pedido.tipo = MSG_PEDIR_CONFIG;
  pedido.sensorId = cfg.sensorId;
  pedido.versao = 1;
  
  bool comunicacaoOk = false;
  
  if (enviarMensagem(pedido)) {
    Serial.println("[CONFIG] Pedido enviado. Aguardando resposta...");
    rf24_message_t resposta;
    if (aguardarResposta(resposta, CONFIG_TIMEOUT_MS)) {
      if (resposta.tipo == MSG_RESP_CONFIG) {
        Serial.println("[CONFIG] ✅ Nova configuração recebida!");
        
        cfg.sleepTimeSec = resposta.config.sleepTimeSec;
        cfg.numLeituras  = resposta.config.numLeituras;
        
        if (cfg.numLeituras < MIN_LEITURAS || cfg.numLeituras > MAX_LEITURAS) {
          Serial.printf("[CONFIG] numLeituras recebido (%d) fora da faixa. Ignorando.\n",
                        cfg.numLeituras);
          cfg.numLeituras = carregarConfig().numLeituras;
        }
        
        salvarConfig(cfg);
        Serial.println("[CONFIG] Salva no NVS.");
        imprimirConfig(cfg);
        comunicacaoOk = true;
      } else {
        Serial.printf("[CONFIG] ⚠️ Tipo inesperado: %d\n", resposta.tipo);
      }
    } else {
      Serial.println("[CONFIG] ❌ Timeout na resposta do concentrador.");
    }
  } else {
    Serial.println("[CONFIG] ❌ Falha ao enviar pedido de configuração.");
  }
  
  // ← FAIL-FAST: Se a comunicação falhou, pula leitura e envio
  if (!comunicacaoOk) {
    Serial.println("[COMUNICAÇÃO] Concentrador não respondeu. Pulando leitura e envio.");
    Serial.println("[COMUNICAÇÃO] Indo direto para Deep Sleep para economizar bateria.");
    uint32_t sleepSec = cfg.sleepTimeSec;
    if (sleepSec < 10) sleepSec = 10;
    if (sleepSec > 86400) sleepSec = 86400;
    entrarDeepSleep(sleepSec);
  }
  
  Serial.println("[COMUNICAÇÃO] ✅ Concentrador respondeu. Prosseguindo com leitura.");
  
  // ==========================================================
  //  FASE 2: Ler o sensor
  // ==========================================================
  float distancia = lerDistanciaComFiltro(cfg.numLeituras);
  float bateria = lerTensaoBateria();
  
  // ==========================================================
  //  FASE 3: Enviar dados ao concentrador
  // ==========================================================
  rf24_message_t dadosMsg;
  memset(&dadosMsg, 0, sizeof(dadosMsg));
  dadosMsg.tipo = MSG_DADOS;
  dadosMsg.sensorId = cfg.sensorId;
  dadosMsg.versao = 1;
  dadosMsg.dados.distanciaCm   = distancia;
  dadosMsg.dados.tensaoBateria = bateria;
  dadosMsg.dados.bootCount     = bootCount;
  dadosMsg.dados.rssi          = 0;
  
  Serial.printf("[DADOS] Enviando: dist=%.1f cm, bat=%.2f V\n", distancia, bateria);
  
  bool enviado = false;
  for (int tentativa = 1; tentativa <= MAX_TENTATIVAS_TX; tentativa++) {
    Serial.printf("[DADOS] Tentativa %d...\n", tentativa);
    if (enviarMensagem(dadosMsg)) {
      Serial.println("[DADOS] ✅ Enviado com sucesso!");
      enviado = true;
      
      // Aguarda ACK do concentrador (opcional)
      rf24_message_t ack;
      if (aguardarResposta(ack, 500)) {
        if (ack.tipo == MSG_ACK) {
          Serial.println("[DADOS] ✅ ACK recebido do concentrador.");
        }
      }
      break;
    }
    Serial.println("[DADOS] Falha, tentando novamente...");
    delay(100);
  }
  
  if (!enviado) {
    Serial.println("[DADOS] ❌ ERRO: Não foi possível enviar após várias tentativas.");
  }
  
  // ==========================================================
  //  FASE 4: Deep Sleep
  // ==========================================================
  uint32_t sleepSec = cfg.sleepTimeSec;
  if (sleepSec < 10) sleepSec = 10;
  if (sleepSec > 86400) sleepSec = 86400;
  entrarDeepSleep(sleepSec);
}

void loop() {
  // Nunca chega aqui - deep sleep no fim do setup()
  delay(10000);
}