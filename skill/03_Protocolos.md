# Protocolos de Comunicação do Sistema

## 🎯 Visão Geral

O sistema utiliza dois protocolos de comunicação distintos, cada um otimizado para uma camada específica:

| Protocolo | Camada | Função | Alcance |
|---|---|---|---|
| **NRF24L01+** | Local (RF 2.4GHz) | Comunicação entre sensores e concentrador | Até 1100m (linha de vista) |
| **MQTT over TLS** | Remoto (Internet) | Comunicação entre concentrador e backend | Global (via broker na nuvem) |

**Por que dois protocolos?**
- **NRF24L01+**: Baixo consumo, ideal para sensores alimentados por bateria, não depende de internet
- **MQTT**: Confiável, escalável, permite acesso remoto e integração com dashboards

**Escalabilidade do NRF24L01+:** O protocolo suporta até **6 sensores simultâneos** (atualmente configurado para 1 sensor ativo devido à interligação das caixas d'água, mas facilmente expansível).

---

## 📻 Protocolo 1: NRF24L01+ (Comunicação Local)

### Especificações Técnicas

| Parâmetro | Valor |
|---|---|
| Frequência | 2.4 GHz (banda ISM) |
| Canais disponíveis | 125 (2400-2525 MHz) |
| Canal utilizado | 76 (fixo, independente do Wi-Fi) |
| Velocidade de dados | 250 kbps (escolhida para máximo alcance) |
| Potência de transmissão | +20 dBm (PA LNA - Power Amplifier + Low Noise Amplifier) |
| Alcance típico | 100-300m (interno), até 1100m (linha de vista) |
| Tamanho máximo do payload | 32 bytes por pacote |
| Endereçamento | 5 bytes por pipe |
| Pipes disponíveis | 6 de leitura, 1 de escrita |
| CRC | 16 bits (detecção de erros) |
| AutoAck | Habilitado (confirmação automática) |
| Retries | 5 tentativas, com delay de 15×250µs entre elas |

### Configuração no Código

```cpp
#include <SPI.h>
#include <RF24.h>

// Definição dos pinos
#define NRF24_CE_PIN   4   // Chip Enable
#define NRF24_CSN_PIN  5   // Chip Select

// Instância do rádio (Hardware SPI)
// Hardware SPI usa pinos fixos do ESP32:
//   SCK  = GPIO 18
//   MOSI = GPIO 23
//   MISO = GPIO 19
RF24 radio(NRF24_CE_PIN, NRF24_CSN_PIN);

void setupNRF24() {
  if (!radio.begin()) {
    Serial.println("[NRF24] ERRO: Hardware não encontrado");
    return;
  }

  // Configurações básicas
  radio.setChannel(76);              // Canal fixo (evita conflito com Wi-Fi)
  radio.setPALevel(RF24_PA_MAX);     // Potência máxima (PA LNA)
  radio.setDataRate(RF24_250KBPS);   // Velocidade baixa = mais alcance
  radio.setAutoAck(true);            // Confirmação automática
  radio.setRetries(5, 15);           // 5 retries, 15×250µs entre elas
  radio.setCRCLength(RF24_CRC_16);   // CRC de 16 bits

  // Configuração de endereços (detalhado abaixo)
  radio.openReadingPipe(0, ENDERECO_CONCENTRADOR);
  for (int i = 0; i < NUM_SENSORES_ESPERADOS && i < 5; i++) {
    radio.openReadingPipe(i + 1, ENDERECOS_SENSORES[i]);
  }

  radio.startListening();
  Serial.println("[NRF24] Inicializado e escutando");
}
```

### Endereçamento e Pipes

**Conceito fundamental:**
- Cada dispositivo NRF24 tem um endereço único de 5 bytes
- Endereços são strings ASCII (ex: "RCVR1", "SNS01")
- O concentrador escuta em múltiplos pipes simultaneamente
- Cada sensor tem seu próprio pipe para receber respostas

**Definição dos endereços:**

```cpp
// Endereço do concentrador (todos os sensores escrevem aqui)
const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";

// Endereços dos sensores (concentrador responde aqui)
const uint8_t ENDERECOS_SENSORES[][6] = {
  "SNS01",  // Sensor 1 (ativo atualmente)
  // "SNS02",  // Sensor 2 (disponível para expansão)
  // "SNS03",  // Sensor 3 (disponível para expansão)
  // "SNS04",  // Sensor 4 (disponível para expansão)
  // "SNS05",  // Sensor 5 (disponível para expansão)
  // "SNS06",  // Sensor 6 (disponível para expansão)
};
const int NUM_SENSORES_ESPERADOS = 1;  // Atualmente 1 sensor ativo, suporta até 6
```

**Configuração no Sensor:**

```cpp
// Sensor escreve para o concentrador
radio.stopListening();
radio.openWritingPipe(ENDERECO_CONCENTRADOR);
radio.write(&msg, sizeof(msg));

// Sensor escuta no seu próprio endereço (para receber respostas)
radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
radio.startListening();
```

**Configuração no Concentrador:**

```cpp
// Concentrador escuta no seu endereço (pipe 0)
radio.openReadingPipe(0, ENDERECO_CONCENTRADOR);

// Concentrador escuta nos endereços dos sensores (pipes 1-5)
for (int i = 0; i < NUM_SENSORES_ESPERADOS && i < 5; i++) {
  radio.openReadingPipe(i + 1, ENDERECOS_SENSORES[i]);
}

radio.startListening();

// Concentrador responde no endereço do sensor específico
void enviarRespostaParaSensor(uint8_t sensorId, const rf24_message_t &resp) {
  if (sensorId == 0 || sensorId > 6) return;  // Suporta sensores 1-6

  radio.stopListening();
  radio.openWritingPipe(ENDERECOS_SENSORES[sensorId - 1]);
  radio.write(&resp, sizeof(resp));

  // Volta para o modo de escuta
  radio.openReadingPipe(0, ENDERECO_CONCENTRADOR);
  radio.startListening();
}
```

**Diagrama de Pipes (configuração atual com 1 sensor):**

```
┌──────────────────────────────────────────────────────┐
│                  CONCENTRADOR                         │
│                                                       │
│  Pipe 0 ← "RCVR1" (escuta pedidos de todos)          │
│  Pipe 1 ← "SNS01" (responde ao sensor 1)             │
│  Pipes 2-5 ← disponíveis para sensores adicionais    │
└──────────────────────────────────────────────────────┘

┌─────────────────┐
│   SENSOR 1      │
│                 │
│   Pipe 0        │
│   ← "SNS01"     │
│                 │
│   Escreve para: │
│   → "RCVR1"     │
└─────────────────┘
```

**Diagrama de Pipes (expansão futura com até 6 sensores):**

```
┌──────────────────────────────────────────────────────┐
│                  CONCENTRADOR                         │
│                                                       │
│  Pipe 0 ← "RCVR1" (escuta pedidos de todos)          │
│  Pipe 1 ← "SNS01" (responde ao sensor 1)             │
│  Pipe 2 ← "SNS02" (responde ao sensor 2)             │
│  Pipe 3 ← "SNS03" (responde ao sensor 3)             │
│  Pipe 4 ← "SNS04" (responde ao sensor 4)             │
│  Pipe 5 ← "SNS05" (responde ao sensor 5)             │
│  Pipe 6 ← "SNS06" (responde ao sensor 6)             │
└──────────────────────────────────────────────────────┘
```

### Estrutura da Mensagem (Protocolo Personalizado)

```cpp
// Tipos de mensagem
#define MSG_PEDIR_CONFIG  1  // Sensor pede configuração
#define MSG_RESP_CONFIG   2  // Concentrador responde configuração
#define MSG_DADOS         3  // Sensor envia dados medidos
#define MSG_ACK           4  // Concentrador confirma recebimento

// Estrutura da mensagem (20 bytes, otimizada para NRF24)
typedef struct __attribute__((packed)) {
  uint8_t  tipo;        // Tipo da mensagem (1-4)
  uint8_t  sensorId;    // ID do sensor (1-255)
  uint8_t  versao;      // Versão do protocolo (para compatibilidade futura)

  union {
    // Mensagem de configuração (concentrador → sensor)
    struct {
      uint32_t sleepTimeSec;   // Tempo de deep sleep em segundos
      uint8_t  numLeituras;    // Número de leituras para média
    } config;

    // Mensagem de dados (sensor → concentrador)
    struct {
      float    distanciaCm;     // Distância ultrassônica (cm)
      float    tensaoBateria;   // Tensão da bateria (V)
      uint32_t bootCount;       // Contagem de boots
      int8_t   rssi;            // Força do sinal (reservado)
    } dados;
  };
} rf24_message_t;
```

**Tamanho da mensagem:** 20 bytes (dentro do limite de 32 bytes do NRF24)

**Exemplos de payloads:**

```
MSG_PEDIR_CONFIG (3 bytes úteis):
┌──────┬──────────┬────────┐
│ tipo │ sensorId │ versao │
│  1   │    1     │   1    │
└──────┴──────────┴────────┘

MSG_RESP_CONFIG (8 bytes úteis):
┌──────┬──────────┬────────┬──────────────┬─────────────┐
│ tipo │ sensorId │ versao │ sleepTimeSec │ numLeituras │
│  2   │    1     │   1    │     300      │      5      │
└──────┴──────────┴────────┴──────────────┴─────────────┘

MSG_DADOS (17 bytes úteis):
┌──────┬──────────┬────────┬─────────────┬──────────────┬───────────┬──────┐
│ tipo │ sensorId │ versao │ distanciaCm │ tensaoBateria│ bootCount │ rssi │
│  3   │    1     │   1    │    48.16    │     3.85     │    125    │  0   │
└──────┴──────────┴────────┴─────────────┴──────────────┴───────────┴──────┘

MSG_ACK (3 bytes úteis):
┌──────┬──────────┬────────┐
│ tipo │ sensorId │ versao │
│  4   │    1     │   1    │
└──────┴──────────┴────────┘
```

### Fluxos de Comunicação NRF24

#### Fluxo 1: Sensor Pede Configuração

```
Sensor                              Concentrador
  │                                        │
  │  1. MSG_PEDIR_CONFIG                   │
  │  (tipo=1, sensorId=1, versao=1)        │
  │ ─────────────────────────────────────> │
  │                                        │
  │                          2. Carrega perfil do NVS
  │                             (geometria, sleep time, etc.)
  │                                        │
  │  3. MSG_RESP_CONFIG                    │
  │  (sleepTimeSec=300, numLeituras=5)     │
  │ <───────────────────────────────────── │
  │                                        │
  │  4. Salva config no NVS                │
  │                                        │
```

**Código do Sensor:**

```cpp
// Envia pedido de configuração
rf24_message_t pedido;
pedido.tipo = MSG_PEDIR_CONFIG;
pedido.sensorId = cfg.sensorId;  // Atualmente 1
pedido.versao = 1;

radio.stopListening();
radio.openWritingPipe(ENDERECO_CONCENTRADOR);
radio.write(&pedido, sizeof(pedido));

// Aguarda resposta com timeout
radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
radio.startListening();

unsigned long start = millis();
const unsigned long CONFIG_TIMEOUT_MS = 1000;

while (millis() - start < CONFIG_TIMEOUT_MS) {
  if (radio.available()) {
    rf24_message_t resposta;
    radio.read(&resposta, sizeof(resposta));

    if (resposta.tipo == MSG_RESP_CONFIG && 
        resposta.sensorId == cfg.sensorId) {
      cfg.sleepTimeSec = resposta.config.sleepTimeSec;
      cfg.numLeituras = resposta.config.numLeituras;
      salvarConfig(cfg);
      Serial.println("[CONFIG] Configuracao recebida");
    }
    break;
  }
  delay(5);
}
```

**Código do Concentrador:**

```cpp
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
```

#### Fluxo 2: Sensor Envia Dados

```
Sensor                              Concentrador
  │                                        │
  │  1. Faz leituras (5x ultrassom)        │
  │  2. Aplica filtro estatístico          │
  │  3. Mede bateria                       │
  │                                        │
  │  4. MSG_DADOS                          │
  │  (distancia=48.16, bateria=3.85)       │
  │ ─────────────────────────────────────> │
  │                                        │
  │                          5. Calcula volume, status
  │                             (geometria cônica ou equivalente)
  │                                        │
  │                          6. Publica no MQTT
  │                             (tópico por sensor)
  │                                        │
  │  7. MSG_ACK                            │
  │  (tipo=4, sensorId=1)                  │
  │ <───────────────────────────────────── │
  │                                        │
  │  8. Entra em deep sleep                │
  │                                        │
```

**Código do Sensor:**

```cpp
// Envia dados medidos
rf24_message_t dadosMsg;
memset(&dadosMsg, 0, sizeof(dadosMsg));
dadosMsg.tipo = MSG_DADOS;
dadosMsg.sensorId = cfg.sensorId;  // Atualmente 1
dadosMsg.versao = 1;
dadosMsg.dados.distanciaCm = distancia;
dadosMsg.dados.tensaoBateria = bateria;
dadosMsg.dados.bootCount = bootCount;

radio.stopListening();
radio.openWritingPipe(ENDERECO_CONCENTRADOR);

bool ok = radio.write(&dadosMsg, sizeof(dadosMsg));

if (ok) {
  Serial.println("[DADOS] Enviado com sucesso");
}

// Aguarda ACK (opcional, com timeout curto)
radio.openReadingPipe(0, ENDERECO_ESTE_SENSOR);
radio.startListening();

unsigned long start = millis();
while (millis() - start < 500) {
  if (radio.available()) {
    rf24_message_t ack;
    radio.read(&ack, sizeof(ack));
    if (ack.tipo == MSG_ACK) {
      Serial.println("[DADOS] ACK recebido");
    }
    break;
  }
  delay(5);
}

// Entra em deep sleep
radio.powerDown();
esp_sleep_enable_timer_wakeup(cfg.sleepTimeSec * 1000000ULL);
esp_deep_sleep_start();
```

**Código do Concentrador:**

```cpp
if (msg.tipo == MSG_DADOS) {
  float distancia = msg.dados.distanciaCm;
  float bateria = msg.dados.tensaoBateria;
  
  // Processa dados
  CaixaPerfil perfil = carregarPerfil(msg.sensorId);
  float litros = calcularVolumeLitros(distancia, perfil);
  float pct = calcularPercentual(distancia, perfil);
  String status = determinarStatus(distancia, perfil);
  
  // Envia ACK
  enviarACKParaSensor(msg.sensorId);
  
  // Publica no MQTT (detalhado na seção MQTT)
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
  
  String topic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + msg.sensorId;
  mqttClient.publish(topic.c_str(), jsonStr.c_str());
}
```

### Vantagens do NRF24L01+

| Vantagem | Descrição |
|---|---|
| Baixo consumo | Ideal para sensores alimentados por bateria |
| Longo alcance | Até 1100m com PA LNA em linha de vista |
| Velocidade adequada | 250 kbps é suficiente para sensores |
| Confiabilidade | AutoAck + retries + CRC 16 bits |
| Independente do Wi-Fi | Canal fixo 76 (não conflita com roteador) |
| Múltiplos dispositivos | Suporta até 6 sensores simultâneos |
| Latência baixa | Comunicação em milissegundos |

### Desvantagens e Limitações

| Desvantagem | Mitigação |
|---|---|
| Configuração complexa | Endereços, pipes, canais exigem atenção |
| Interferência 2.4GHz | Canal fixo 76 (longe dos canais Wi-Fi típicos) |
| Linha de vista | Obstáculos reduzem alcance (usar PA LNA) |
| Sem criptografia nativa | Implementar AES-128 se necessário |
| Payload limitado (32 bytes) | Estrutura compacta de 20 bytes |

---

## 🌐 Protocolo 2: MQTT over TLS (Comunicação Remota)

### Especificações Técnicas

| Parâmetro | Valor |
|---|---|
| Protocolo | MQTT 3.1.1 |
| Broker | HiveMQ Cloud (gerenciado) |
| Porta | 8883 (TLS/SSL) |
| QoS | 0 (no máximo) para leituras, 1 para configurações |
| Retain | Sim (para mensagens de status) |
| Keepalive | 60 segundos |
| Buffer size | 2048 bytes |
| Autenticação | Usuário + Senha |
| Criptografia | TLS (certificado do broker) |

### Configuração no Código

```cpp
#include <WiFi.h>
#include <WiFiClientSecure.h>
#include <PubSubClient.h>

WiFiClientSecure wifiClient;
PubSubClient mqttClient(wifiClient);

// Configurações do broker (definidas em secrets.h)
// MQTT_HOST, MQTT_PORT, MQTT_USER, MQTT_PASSWORD

void setupMQTT() {
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setCallback(mqttCallback);
  mqttClient.setBufferSize(2048);
  wifiClient.setInsecure();  // Ignora verificação de certificado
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
  
  Serial.printf(" FALHA! rc=%d\n", mqttClient.state());
  return false;
}

bool checkMQTT() {
  if (!mqttClient.connected()) return connectMQTT();
  mqttClient.loop();  // Processa mensagens recebidas
  return true;
}
```

### Estrutura de Tópicos

```
casa/
└── caixa_agua/
    ├── leitura/1        ← Tópico para dados do sensor 1 (ativo)
    │   ├── dados        ← JSON com volume, percentual, status, etc.
    │   └── status       ← Mensagem retained com status atual (normal/baixo/etc.)
    ├── leitura/2        ← Tópico disponível para sensor 2 (expansão futura)
    │   ├── dados
    │   └── status
    ├── leitura/3        ← Tópico disponível para sensor 3 (expansão futura)
    │   ├── dados
    │   └── status
    ├── leitura/4        ← Tópico disponível para sensor 4 (expansão futura)
    │   ├── dados
    │   └── status
    ├── leitura/5        ← Tópico disponível para sensor 5 (expansão futura)
    │   ├── dados
    │   └── status
    ├── leitura/6        ← Tópico disponível para sensor 6 (expansão futura)
    │   ├── dados
    │   └── status
    └── config/set       ← Tópico para enviar configurações (sensorId especificável)
```

**Exemplo de payload MQTT para leitura/sensorId:**
```json
{
  "timestamp": 1784179351,
  "sensor_id": 1,
  "distancia_cm": 48.16,
  "volume_litros": 682.5,
  "percentual": 74.0,
  "status": "normal",
  "tensao_bateria_v": 3.85
}
```

**Exemplo de payload MQTT para config/set:**
```json
{
  "sensorId": 1,
  "formato": 1,
  "diametroSuperiorCm": 222.57,
  "diametroInferiorCm": 222.57,
  "alturaMaxCm": 70.0,
  "alturaMinCm": 10.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

### Fluxo de Comunicação MQTT

```
Concentrador                              Broker MQTT               Raspberry Pi (Backend)
  │                                             │                         │
  │  1. Conecta ao broker (TLS/SSL)             │                         │
  │  ────────────────────────────────────────>  │                         │
  │                                             │                         │
  │  2. Inscreve-se em casa/caixa_agua/config/set │                         │
  │  <────────────────────────────────────────  │                         │
  │                                             │                         │
  │  3. Publica dados em casa/caixa_agua/leitura/1 │                     │
  │  ────────────────────────────────────────>  │                         │
  │                                             │  4. Recebe e armazena no SQLite  │
  │                                             │  <────────────────────────────── │
  │                                             │                         │
  │  5. (Opcional) Publica status retained      │                     │
  │  ────────────────────────────────────────>  │                         │
  │                                             │  6. Atualiza status no SQLite    │
  │                                             │  <────────────────────────────── │
```

### Vantagens do MQTT over TLS

| Vantagem | Descrição |
|---|---|
| Confiabilidade | QoS garantido, confirmação de entrega |
| Escalabilidade | Fácil de adicionar mais sensores/tópicos |
| Acesso remoto | Disponível globalmente via internet |
| Integração | Compatível com Grafana, Home Assistant, etc. |
| Segurança | Criptografia TLS/SSL, autenticação |
| Mensagens retained | Estado sempre disponível para novos clientes |
| Flexibilidade | QoS configurável por tipo de mensagem |

### Desvantagens e Limitações

| Desvantagem | Mitigação |
|---|---|
| Maior consumo | Concentrador precisa de energia constante |
| Dependência de internet | Funcionalidade local mantida via NRF24 + LittleFS |
| Latência maior | Comunicação em centésimos de segundos (vs milissegundos do NRF24) |
| Complexidade de configuração | Certificados, autenticação, tópicos |
| Custo do broker | HiveMQ Cloud gratuito até certo limite, alternativas disponíveis |

---

## 📊 Determinação de Status e Alertas

*(Esta seção permanece quase idêntica, com atualização mínima nos exemplos)*

### Thresholds Configurados

| Status | Percentual | Descrição |
|---|---|---|
| **cheia** | > 90% | Caixa acima do nível ideal |
| **normal** | 50% - 90% | Operação normal |
| **baixo** | 20% - 50% | Atenção: nível reduzido |
| **critico** | < 20% | Alerta: caixa quase vazia |

### Código de Determinação

```cpp
const float STATUS_CHEIA_PCT  = 90.0;
const float STATUS_NORMAL_PCT = 50.0;
const float STATUS_BAIXO_PCT  = 20.0;

String determinarStatus(float distanciaCm, const CaixaPerfil &perfil) {
  float pct = calcularPercentual(distanciaCm, perfil);
  
  if (pct > STATUS_CHEIA_PCT) return "cheia";
  if (pct > STATUS_NORMAL_PCT) return "normal";
  if (pct > STATUS_BAIXO_PCT) return "baixo";
  return "critico";
}
```

### Lógica de Alertas Inteligentes

O sistema envia alertas (Telegram/OneSignal) **apenas quando o nível está baixando**:

| Transição | Alerta? | Tipo |
|---|---|---|
| cheia → normal | ❌ Não | Nível ainda está bom |
| normal → baixo | ✅ Sim | ⚠️ NÍVEL BAIXO |
| baixo → critico | ✅ Sim | 🚨 NÍVEL CRÍTICO |
| critico → baixo | ❌ Não | Nível subindo (enchendo) |
| baixo → normal | ❌ Não | Nível subindo (enchendo) |
| normal → cheia | ❌ Não | Nível subindo (enchendo) |

**Por que apenas na descida?**
- Evita alertas desnecessários quando a caixa está enchendo
- Foca no problema real: falta de água
- Reduz fadiga de alertas

**Nota sobre múltiplos sensores:** Cada sensor tem seu próprio estado e gera alertas independentes com base em seu nível de água relativo à sua caixa específica.

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Este documento
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código fonte do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns