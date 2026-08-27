# Código Fonte do Sensor ESP32

## 🎯 Visão Geral

Este documento contém o código fonte completo do sensor ESP32, responsável por:

- Medir distância até a superfície da água (JSN-SR04M)
- Medir tensão da bateria (ADC com divisor)
- Aplicar filtro de leituras (descarte de outliers)
- Comunicar-se com o concentrador via NRF24L01+
- Solicitar e receber configurações dinâmicas
- Gerenciar deep sleep para economia de energia
- Persistir configurações e contagem de boots no NVS

---

## 📁 Estrutura de Arquivos

```
sensor_v1/
├── sensor_v1.ino          ← Código principal
├── secrets.h              ← Credenciais (NÃO vai para o GitHub)
└── secrets.example.h      ← Template público
```

---

## 📄 Arquivo: secrets.example.h

```cpp
/*
 * ============================================================
 *  TEMPLATE DE CREDENCIAIS - SENSOR
 *  Copie este arquivo para "secrets.h" e preencha com seus dados
 *  
 *  ⚠️  NÃO FAÇA COMMIT DO ARQUIVO "secrets.h" NO GITHUB!
 * ============================================================
 */
#ifndef SECRETS_H
#define SECRETS_H

// ============================================================
//  IDENTIFICAÇÃO DO SENSOR
// ============================================================
// ID único deste sensor (1 a 255)
// Deve corresponder ao endereço definido em ENDERECO_ESTE_SENSOR
const uint8_t SENSOR_ID = 1;

#endif // SECRETS_H
```

---

## 📄 Arquivo: sensor_v1.ino (Código Completo)

```cpp
/*
* ============================================================
*  SENSOR DE NÍVEL DE ÁGUA - v3 (NRF24L01+ + JSN-SR04M)
*  ESP32 38 pinos + NRF24L01+ PA LNA + JSN-SR04M
*  
*  FUNCIONALIDADES:
*  - Mede distância com sensor ultrassônico JSN-SR04M
*  - Aplica filtro de leituras (descarta outliers)
*  - Mede tensão da bateria via ADC
*  - Comunica com concentrador via NRF24L01+
*  - Solicita configurações dinâmicas (sleep time, num leituras)
*  - Gerencia deep sleep para economia de energia
*  - Persiste configurações e boot count no NVS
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
*  JSN-SR04M (Ultrassônico):
*    VCC  → 5V
*    GND  → GND
*    TRIG → GPIO 26
*    ECHO → GPIO 25 (via divisor de tensão 4.7kΩ + 9.4kΩ)
*  
*  Bateria (ADC):
*    Bateria (+) → [10kΩ] ─┬─ GPIO 34
*                          │
*                       [10kΩ]
*                          │
*    Bateria (-) ──────────┴─ GND
*  
*  BIBLIOTECAS NECESSÁRIAS:
*    - RF24 (por TMRh20)
*    - Preferences (nativo do ESP32)
* ============================================================
*/

#include <SPI.h>
#include <RF24.h>
#include <Preferences.h>
#include <esp_sleep.h>
#include "secrets.h"

// ============================================================
//  CONFIGURAÇÕES DO NRF24L01+
// ============================================================
#define NRF24_CE_PIN   4
#define NRF24_CSN_PIN  5

const uint8_t NRF24_CHANNEL = 76;  // Canal fixo (deve ser igual ao concentrador)

// Endereço do concentrador (para onde o sensor envia mensagens)
const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";

// Endereço deste sensor específico
// ⚠️ Deve ser diferente para cada sensor (SNS01, SNS02, SNS03, etc.)
const uint8_t ENDERECO_ESTE_SENSOR[] = "SNS01";

// ============================================================
//  CONFIGURAÇÕES DO SENSOR ULTRASSÔNICO
// ============================================================
#define TRIG_PIN 26
#define ECHO_PIN 25

// Limites físicos do JSN-SR04M
const float DISTANCIA_MINIMA_CM = 25.0;   // Zona cega do sensor
const float DISTANCIA_MAXIMA_CM = 450.0;  // Alcance máximo confiável

// ============================================================
//  CONFIGURAÇÕES DO ADC (BATERIA)
// ============================================================
#define BATERIA_ADC_PIN 34

// Fator de calibração do divisor de tensão
// Ajuste conforme seu divisor real (típico: 2.0 para divisor 10kΩ+10kΩ)
const float FATOR_DIVISOR_TENSAO = 2.0;

// Tensões de referência da bateria
const float BATERIA_MAX_V = 4.2;   // Bateria 100% carregada
const float BATERIA_MIN_V = 3.0;   // Bateria 0% (corte)

// ============================================================
//  CONFIGURAÇÕES PADRÃO (usadas até receber config do concentrador)
// ============================================================
const uint32_t DEFAULT_SLEEP_TIME_SEC = 300;  // 5 minutos
const uint8_t  DEFAULT_NUM_LEITURAS   = 5;

// ============================================================
//  TIMEOUTS
// ============================================================
const unsigned long CONFIG_TIMEOUT_MS = 1000;  // Timeout para receber config
const unsigned long ACK_TIMEOUT_MS    = 500;   // Timeout para receber ACK

// ============================================================
//  PROTOCOLO DE COMUNICAÇÃO (MESMO DO CONCENTRADOR)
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
//  CONFIGURAÇÃO PERSISTENTE DO SENSOR
// ============================================================
struct SensorConfig {
  uint8_t  sensorId;
  uint32_t sleepTimeSec;
  uint8_t  numLeituras;
  uint32_t bootCount;
};

// ============================================================
//  VARIÁVEIS GLOBAIS
// ============================================================
RF24 radio(NRF24_CE_PIN, NRF24_CSN_PIN);
Preferences prefs;
SensorConfig cfg;

// ============================================================
//  PROTÓTIPOS
// ============================================================
void setupNRF24();
void carregarConfig();
void salvarConfig();
void incrementarBootCount();
void solicitarConfig();
float lerDistanciaCm();
float lerDistanciaComFiltro(int numLeituras);
float lerTensaoBateria();
void enviarDados(float distancia, float bateria);
void entrarDeepSleep(uint32_t segundos);
void imprimirStatus();

// ============================================================
//  SETUP
// ============================================================
void setup() {
  Serial.begin(115200);
  delay(500);
  
  Serial.println("\n\n========================================");
  Serial.println("  SENSOR DE NÍVEL - v3");
  Serial.printf("  Sensor ID: %d\n", SENSOR_ID);
  Serial.println("========================================");
  
  // Configura pinos do ultrassônico
  pinMode(TRIG_PIN, OUTPUT);
  pinMode(ECHO_PIN, INPUT);
  
  // Configura pino do ADC
  analogReadResolution(12);        // 12 bits (0-4095)
  analogSetAttenuation(ADC_11db);  // Range 0-3.3V
  
  // Carrega configurações do NVS
  carregarConfig();
  incrementarBootCount();
  salvarConfig();
  
  // Inicializa NRF24
  setupNRF24();
  
  // Solicita configurações atualizadas do concentrador
  solicitarConfig();
  
  imprimirStatus();
}

// ============================================================
//  LOOP PRINCIPAL
// ============================================================
void loop() {
  Serial.println("\n[SENSOR] Iniciando ciclo de medição...");
  
  // 1. Faz leituras com filtro
  float distancia = lerDistanciaComFiltro(cfg.numLeituras);
  
  if (distancia < 0) {
    Serial.println("[SENSOR] ❌ Leituras inválidas. Pulando este ciclo.");
    entrarDeepSleep(cfg.sleepTimeSec);
    return;
  }
  
  Serial.printf("[SENSOR] Distância filtrada: %.2f cm\n", distancia);
  
  // 2. Mede bateria
  float bateria = lerTensaoBateria();
  Serial.printf("[SENSOR] Tensão da bateria: %.2f V\n", bateria);
  
  // 3. Envia dados ao concentrador
  enviarDados(distancia, bateria);
  
  // 4. Entra em deep sleep
  entrarDeepSleep(cfg.sleepTimeSec);
}

// ============================================================
//  INICIALIZAÇÃO DO NRF24L01+
// ============================================================
void setupNRF24() {
  Serial.println("[NRF24] Inicializando com Hardware SPI...");
  
  if (!radio.begin()) {
    Serial.println("[NRF24] ❌ ERRO! Hardware não encontrado.");
    Serial.println("[NRF24] Verifique a fiação e o capacitor 100µF!");
    // Continua mesmo com erro (vai entrar em deep sleep)
    return;
  }
  
  radio.setChannel(NRF24_CHANNEL);
  radio.setPALevel(RF24_PA_MAX);          // Potência máxima
  radio.setDataRate(RF24_250KBPS);        // Velocidade baixa (mais alcance)
  radio.setAutoAck(true);                 // Confirmação automática
  radio.setRetries(5, 15);                // 5 retries, 15x250µs
  radio.setCRCLength(RF24_CRC_16);        // CRC 16 bits
  
  // Escuta no endereço deste sensor (para receber respostas)
  radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
  
  radio.startListening();
  
  Serial.printf("[NRF24] ✅ Inicializado no canal %d\n", NRF24_CHANNEL);
  Serial.print("[NRF24] Escutando em: ");
  for (int i = 0; i < 5; i++) Serial.print((char)ENDERECO_ESTE_SENSOR[i]);
  Serial.println();
}

// ============================================================
//  GERENCIAMENTO DE CONFIGURAÇÕES (NVS)
// ============================================================
void carregarConfig() {
  cfg.sensorId     = SENSOR_ID;
  cfg.sleepTimeSec = DEFAULT_SLEEP_TIME_SEC;
  cfg.numLeituras  = DEFAULT_NUM_LEITURAS;
  cfg.bootCount    = 0;
  
  prefs.begin("sensor", true);  // true = somente leitura
  cfg.sleepTimeSec = prefs.getUInt("sleep", DEFAULT_SLEEP_TIME_SEC);
  cfg.numLeituras  = prefs.getUChar("leituras", DEFAULT_NUM_LEITURAS);
  cfg.bootCount    = prefs.getUInt("boot", 0);
  prefs.end();
  
  Serial.printf("[NVS] Config carregada: sleep=%u s, leituras=%d, boot=%u\n",
                cfg.sleepTimeSec, cfg.numLeituras, cfg.bootCount);
}

void salvarConfig() {
  prefs.begin("sensor", false);  // false = leitura e escrita
  prefs.putUInt("sleep", cfg.sleepTimeSec);
  prefs.putUChar("leituras", cfg.numLeituras);
  prefs.putUInt("boot", cfg.bootCount);
  prefs.end();
  
  Serial.println("[NVS] Config salva");
}

void incrementarBootCount() {
  cfg.bootCount++;
  Serial.printf("[BOOT] Contagem de boots: %u\n", cfg.bootCount);
}

// ============================================================
//  COMUNICAÇÃO COM O CONCENTRADOR
// ============================================================
void solicitarConfig() {
  Serial.println("[CONFIG] Solicitando configurações ao concentrador...");
  
  // Monta mensagem de pedido de config
  rf24_message_t pedido;
  memset(&pedido, 0, sizeof(pedido));
  pedido.tipo = MSG_PEDIR_CONFIG;
  pedido.sensorId = cfg.sensorId;
  pedido.versao = 1;
  
  // Envia para o concentrador
  radio.stopListening();
  radio.openWritingPipe(ENDERECO_CONCENTRADOR);
  
  bool ok = radio.write(&pedido, sizeof(pedido));
  
  if (!ok) {
    Serial.println("[CONFIG] ❌ Falha ao enviar pedido. Usando config local.");
    radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
    radio.startListening();
    return;
  }
  
  Serial.println("[CONFIG] ✅ Pedido enviado. Aguardando resposta...");
  
  // Aguarda resposta com timeout
  radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
  radio.startListening();
  
  unsigned long start = millis();
  while (millis() - start < CONFIG_TIMEOUT_MS) {
    if (radio.available()) {
      rf24_message_t resposta;
      radio.read(&resposta, sizeof(resposta));
      
      if (resposta.tipo == MSG_RESP_CONFIG && resposta.sensorId == cfg.sensorId) {
        // Atualiza configurações
        cfg.sleepTimeSec = resposta.config.sleepTimeSec;
        cfg.numLeituras  = resposta.config.numLeituras;
        
        Serial.printf("[CONFIG] ✅ Config recebida: sleep=%u s, leituras=%d\n",
                      cfg.sleepTimeSec, cfg.numLeituras);
        
        // Salva no NVS
        salvarConfig();
        return;
      }
    }
    delay(5);
  }
  
  Serial.println("[CONFIG] ⚠️ Timeout. Usando config local.");
}

void enviarDados(float distancia, float bateria) {
  Serial.println("[DADOS] Enviando dados ao concentrador...");
  
  // Monta mensagem de dados
  rf24_message_t dadosMsg;
  memset(&dadosMsg, 0, sizeof(dadosMsg));
  dadosMsg.tipo = MSG_DADOS;
  dadosMsg.sensorId = cfg.sensorId;
  dadosMsg.versao = 1;
  dadosMsg.dados.distanciaCm = distancia;
  dadosMsg.dados.tensaoBateria = bateria;
  dadosMsg.dados.bootCount = cfg.bootCount;
  dadosMsg.dados.rssi = 0;  // Reservado
  
  // Envia para o concentrador
  radio.stopListening();
  radio.openWritingPipe(ENDERECO_CONCENTRADOR);
  
  bool ok = radio.write(&dadosMsg, sizeof(dadosMsg));
  
  if (ok) {
    Serial.println("[DADOS] ✅ Enviado com sucesso");
  } else {
    Serial.println("[DADOS] ❌ Falha ao enviar");
  }
  
  // Aguarda ACK (opcional, com timeout curto)
  radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
  radio.startListening();
  
  unsigned long start = millis();
  while (millis() - start < ACK_TIMEOUT_MS) {
    if (radio.available()) {
      rf24_message_t ack;
      radio.read(&ack, sizeof(ack));
      
      if (ack.tipo == MSG_ACK && ack.sensorId == cfg.sensorId) {
        Serial.println("[DADOS] ✅ ACK recebido do concentrador");
        return;
      }
    }
    delay(5);
  }
  
  Serial.println("[DADOS] ⚠️ ACK não recebido (timeout)");
}

// ============================================================
//  LEITURA DO SENSOR ULTRASSÔNICO
// ============================================================
float lerDistanciaCm() {
  // Garante que TRIG está em LOW
  digitalWrite(TRIG_PIN, LOW);
  delayMicroseconds(2);
  
  // Envia pulso de 10µs
  digitalWrite(TRIG_PIN, HIGH);
  delayMicroseconds(10);
  digitalWrite(TRIG_PIN, LOW);
  
  // Mede duração do pulso no ECHO
  unsigned long duration = pulseIn(ECHO_PIN, HIGH, 30000);  // Timeout 30ms
  
  if (duration == 0) {
    return -1.0;  // Sem resposta do sensor
  }
  
  // Converte para centímetros
  // Velocidade do som: 343 m/s = 0.0343 cm/µs
  // Distância = (duration × 0.0343) / 2 (ida e volta)
  float distancia = (duration * 0.0343) / 2.0;
  
  // Valida range
  if (distancia < DISTANCIA_MINIMA_CM || distancia > DISTANCIA_MAXIMA_CM) {
    return -1.0;  // Fora do range válido
  }
  
  return distancia;
}

// ============================================================
//  FILTRO DE LEITURAS (DESCARTE DE OUTLIERS)
// ============================================================
float lerDistanciaComFiltro(int numLeituras) {
  if (numLeituras < 1) numLeituras = 1;
  if (numLeituras > 20) numLeituras = 20;  // Limita para não travar
  
  float leituras[20];
  int validas = 0;
  
  Serial.printf("[FILTRO] Coletando %d leituras...\n", numLeituras);
  
  // Coleta múltiplas leituras
  for (int i = 0; i < numLeituras; i++) {
    float d = lerDistanciaCm();
    
    if (d > 0) {
      leituras[validas++] = d;
      Serial.printf("  Leitura %d: %.2f cm ✓\n", i + 1, d);
    } else {
      Serial.printf("  Leitura %d: inválida ✗\n", i + 1);
    }
    
    delay(60);  // Intervalo entre leituras (evita interferência)
  }
  
  if (validas == 0) {
    Serial.println("[FILTRO] ❌ Nenhuma leitura válida");
    return -1.0;
  }
  
  // Ordena as leituras (bubble sort)
  for (int i = 0; i < validas - 1; i++) {
    for (int j = i + 1; j < validas; j++) {
      if (leituras[j] < leituras[i]) {
        float temp = leituras[i];
        leituras[i] = leituras[j];
        leituras[j] = temp;
      }
    }
  }
  
  Serial.print("[FILTRO] Leituras ordenadas: ");
  for (int i = 0; i < validas; i++) {
    Serial.printf("%.1f ", leituras[i]);
  }
  Serial.println();
  
  // Descarta maior e menor se tiver 3+ leituras
  int inicio = 0, fim = validas;
  if (validas >= 3) {
    inicio = 1;
    fim = validas - 1;
    Serial.println("[FILTRO] Descartando maior e menor");
  }
  
  // Calcula média das leituras válidas
  float soma = 0;
  for (int i = inicio; i < fim; i++) {
    soma += leituras[i];
  }
  
  float media = soma / (fim - inicio);
  Serial.printf("[FILTRO] Média final: %.2f cm\n", media);
  
  return media;
}

// ============================================================
//  LEITURA DA BATERIA (ADC)
// ============================================================
float lerTensaoBateria() {
  // Faz 10 leituras e tira a média (reduz ruído do ADC)
  const int NUM_AMOSTRAS = 10;
  long soma = 0;
  
  for (int i = 0; i < NUM_AMOSTRAS; i++) {
    soma += analogRead(BATERIA_ADC_PIN);
    delay(5);
  }
  
  float mediaADC = (float)soma / NUM_AMOSTRAS;
  
  // Converte para tensão
  // ADC 12 bits: 0-4095 → 0-3.3V (com atenuação 11dB)
  float tensaoADC = (mediaADC / 4095.0) * 3.3;
  
  // Aplica fator do divisor de tensão
  float tensaoBateria = tensaoADC * FATOR_DIVISOR_TENSAO;
  
  return tensaoBateria;
}

float calcularPercentualBateria(float tensao) {
  if (tensao >= BATERIA_MAX_V) return 100.0;
  if (tensao <= BATERIA_MIN_V) return 0.0;
  
  // Curva linear simplificada (bateria LiPo)
  return ((tensao - BATERIA_MIN_V) / (BATERIA_MAX_V - BATERIA_MIN_V)) * 100.0;
}

// ============================================================
//  DEEP SLEEP
// ============================================================
void entrarDeepSleep(uint32_t segundos) {
  Serial.printf("\n[SLEEP] Entrando em deep sleep por %u segundos...\n", segundos);
  Serial.println("[SLEEP] ========================================\n");
  
  Serial.flush();  // Garante que tudo foi impresso antes de dormir
  
  // Desliga o rádio para economizar energia
  radio.powerDown();
  
  // Configura wakeup por timer
  esp_sleep_enable_timer_wakeup(segundos * 1000000ULL);
  
  // Entra em deep sleep
  esp_deep_sleep_start();
  
  // ⚠️ O código NUNCA chega aqui após deep sleep
  // Após o wakeup, o ESP32 reinicia do setup()
}

// ============================================================
//  IMPRIME STATUS INICIAL
// ============================================================
void imprimirStatus() {
  Serial.println("\n========================================");
  Serial.println("  STATUS DO SENSOR");
  Serial.println("========================================");
  Serial.printf("  Sensor ID:       %d\n", cfg.sensorId);
  Serial.printf("  Boot count:      %u\n", cfg.bootCount);
  Serial.printf("  Sleep time:      %u s\n", cfg.sleepTimeSec);
  Serial.printf("  Num. leituras:   %d\n", cfg.numLeituras);
  Serial.printf("  Canal NRF24:     %d\n", NRF24_CHANNEL);
  Serial.print("  Endereço sensor: ");
  for (int i = 0; i < 5; i++) Serial.print((char)ENDERECO_ESTE_SENSOR[i]);
  Serial.println();
  Serial.print("  Endereço conc.:  ");
  for (int i = 0; i < 5; i++) Serial.print((char)ENDERECO_CONCENTRADOR[i]);
  Serial.println();
  Serial.println("========================================\n");
}
```

---

## 🔧 Configuração para Múltiplos Sensores

Para adicionar um segundo sensor, basta alterar duas coisas:

### 1. No arquivo `secrets.h` do Sensor 2:

```cpp
const uint8_t SENSOR_ID = 2;
```

### 2. No arquivo `sensor_v1.ino` do Sensor 2:

```cpp
const uint8_t ENDERECO_ESTE_SENSOR[] = "SNS02";  // Era "SNS01"
```

### 3. No concentrador, já está preparado:

```cpp
const uint8_t ENDERECOS_SENSORES[][6] = {
  "SNS01",  // Sensor 1
  "SNS02",  // Sensor 2
  "SNS03",  // Sensor 3
};
```

---

## 📊 Fluxo de Execução

```
[BOOT]
  │
  ├─→ Inicializa Serial, pinos, ADC
  │
  ├─→ Carrega config do NVS
  │
  ├─→ Incrementa boot count
  │
  ├─→ Inicializa NRF24
  │
  ├─→ Solicita config ao concentrador
  │     │
  │     ├─→ Se receber: atualiza NVS
  │     └─→ Se timeout: usa config local
  │
  └─→ [LOOP]
        │
        ├─→ Faz leituras com filtro
        │     │
        │     ├─→ 5 leituras do ultrassom
        │     ├─→ Ordena
        │     ├─→ Descarta maior e menor
        │     └─→ Calcula média
        │
        ├─→ Mede bateria (10 amostras)
        │
        ├─→ Envia dados ao concentrador
        │     │
        │     ├─→ MSG_DADOS
        │     └─→ Aguarda ACK (500ms)
        │
        └─→ Entra em deep sleep
              │
              └─→ Após timeout: reinicia do [BOOT]
```

---

## 🔋 Estimativa de Consumo

### Perfil de Consumo

| Estado | Duração | Consumo | Energia |
|---|---|---|---|
| Deep sleep | 300s | ~10 µA | 3 mAs |
| Setup + config | 2s | ~150 mA | 300 mAs |
| 5 leituras ultrassom | 0.5s | ~20 mA | 10 mAs |
| 10 leituras ADC | 0.1s | ~160 mA | 16 mAs |
| Envio NRF24 TX | 0.1s | ~120 mA | 12 mAs |
| Aguarda ACK | 0.5s | ~50 mA | 25 mAs |
| **Total por ciclo** | **303.2s** | - | **393 mAs** |

### Autonomia com Bateria 18650 (3000mAh)

```
Autonomia = 3000 mAh / (393 mAs / 303.2 s × 3600 s/h)
Autonomia = 3000 / 4.67
Autonomia ≈ 642 horas ≈ 27 dias
```

### Como Aumentar a Autonomia

| Ação | Economia Estimada |
|---|---|
| Aumentar sleep de 5min para 10min | +45% |
| Reduzir leituras de 5 para 3 | +5% |
| Reduzir potência NRF24 (PA_LOW) | +10% |
| Usar ESP32 com PSRAM desativada | +3% |
| **Combinação total** | **~70%** |

---

## ⚙️ Parâmetros Configuráveis

### Via NVS (recebidos do concentrador)

| Parâmetro | Padrão | Descrição |
|---|---|---|
| `sleepTimeSec` | 300 | Tempo de deep sleep (segundos) |
| `numLeituras` | 5 | Número de leituras para filtro |

### Hardcoded no código

| Parâmetro | Valor | Descrição |
|---|---|---|
| `NRF24_CHANNEL` | 76 | Canal RF (deve bater com concentrador) |
| `DISTANCIA_MINIMA_CM` | 25 | Zona cega do ultrassom |
| `DISTANCIA_MAXIMA_CM` | 450 | Alcance máximo |
| `FATOR_DIVISOR_TENSAO` | 2.0 | Calibração do divisor |
| `BATERIA_MAX_V` | 4.2 | Tensão máxima (100%) |
| `BATERIA_MIN_V` | 3.0 | Tensão mínima (0%) |
| `CONFIG_TIMEOUT_MS` | 1000 | Timeout para pedir config |
| `ACK_TIMEOUT_MS` | 500 | Timeout para ACK |

---

## 🧪 Calibração do ADC (Bateria)

O ADC do ESP32 não é linear e tem tolerância. Para calibrar:

### 1. Meça a tensão real da bateria com multímetro

Exemplo: 4.05V

### 2. Observe a leitura do sensor no Serial

Exemplo: 3.92V

### 3. Calcule o fator de correção

```
Fator = Tensão real / Tensão lida
Fator = 4.05 / 3.92 = 1.033
```

### 4. Ajuste no código

```cpp
const float FATOR_DIVISOR_TENSAO = 2.0 * 1.033;  // 2.066
```

### 5. Repita o teste para validar

---

## 🐛 Troubleshooting Específico do Sensor

### Problema: NRF24 não inicializa

**Sintoma:** `[NRF24] ❌ ERRO! Hardware não encontrado.`

**Soluções:**
1. Verificar capacitor 100µF entre VCC e GND do NRF24
2. Verificar alimentação 3.3V estável
3. Testar com fios mais curtos (<10cm)
4. Verificar pinos CE (4) e CSN (5)
5. Trocar o módulo NRF24

### Problema: Leituras do ultrassom inconsistentes

**Sintoma:** Distância varia muito entre ciclos

**Soluções:**
1. Aumentar `numLeituras` de 5 para 10
2. Verificar se o sensor está bem fixado (sem vibração)
3. Limpar o transdutor do JSN-SR04M
4. Verificar divisor de tensão do ECHO (deve estar 3.3V)
5. Verificar se não há objetos flutuantes na água

### Problema: Sensor não recebe config do concentrador

**Sintoma:** `[CONFIG] ⚠️ Timeout. Usando config local.`

**Soluções:**
1. Verificar se concentrador está ligado e escutando
2. Verificar se os endereços estão corretos (5 bytes)
3. Verificar se o canal é o mesmo (76)
4. Aproximar os dispositivos para teste
5. Verificar se concentrador tem perfil para este sensorId

### Problema: Bateria mostra valor errado

**Sintoma:** Tensão muito alta ou muito baixa

**Soluções:**
1. Verificar divisor de tensão (10kΩ + 10kΩ)
2. Calibrar `FATOR_DIVISOR_TENSAO`
3. Verificar se GPIO 34 está correto (somente entrada)
4. Medir com multímetro para comparar

### Problema: Sensor não acorda do deep sleep

**Sintoma:** Sensor para de funcionar após algum tempo

**Soluções:**
1. Verificar se `esp_sleep_enable_timer_wakeup()` está correto
2. Verificar se não há periféricos consumindo energia
3. Medir consumo com multímetro em modo µA
4. Verificar se a bateria não está muito fraca (<3.0V)

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns