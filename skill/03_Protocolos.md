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
  radio.setRetries(5, 15);           // 5 retries, 15×250µs entre eles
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
  "SNS01",  // Sensor 1
  "SNS02",  // Sensor 2
  "SNS03",  // Sensor 3
};
const int NUM_SENSORES_ESPERADOS = 3;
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
  if (sensorId == 0 || sensorId > NUM_SENSORES_ESPERADOS) return;
  
  radio.stopListening();
  radio.openWritingPipe(ENDERECOS_SENSORES[sensorId - 1]);
  radio.write(&resp, sizeof(resp));
  
  // Volta para o modo de escuta
  radio.openReadingPipe(0, ENDERECO_CONCENTRADOR);
  radio.startListening();
}
```

**Diagrama de Pipes:**

```
┌──────────────────────────────────────────────────────┐
│                  CONCENTRADOR                         │
│                                                       │
│  Pipe 0 ← "RCVR1" (escuta pedidos de todos)          │
│  Pipe 1 ← "SNS01" (responde ao sensor 1)             │
│  Pipe 2 ← "SNS02" (responde ao sensor 2)             │
│  Pipe 3 ← "SNS03" (responde ao sensor 3)             │
│                                                       │
└──────────────────────────────────────────────────────┘

┌─────────────────┐  ┌─────────────────┐  ┌─────────────────┐
│   SENSOR 1      │  │   SENSOR 2      │  │   SENSOR 3      │
│                 │  │                 │  │                 │
│   Pipe 0        │  │   Pipe 0        │  │   Pipe 0        │
│   ← "SNS01"     │  │   ← "SNS02"     │  │   ← "SNS03"     │
│                 │  │                 │  │                 │
│   Escreve para: │  │   Escreve para: │  │   Escreve para: │
│   → "RCVR1"     │  │   → "RCVR1"     │  │   → "RCVR1"     │
└─────────────────┘  └─────────────────┘  └─────────────────┘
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
pedido.sensorId = cfg.sensorId;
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
  │                             (geometria cônica)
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
dadosMsg.sensorId = cfg.sensorId;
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
    ├── leitura/
    │   ├── 1          ← Dados do sensor 1
    │   ├── 2          ← Dados do sensor 2
    │   └── 3          ← Dados do sensor 3
    ├── config/
    │   └── set        ← Configurações (usuário → concentrador)
    └── status/
        ├── 1          ← Status atual sensor 1 (retained)
        ├── 2          ← Status atual sensor 2 (retained)
        └── 3          ← Status atual sensor 3 (retained)

casa/
└── raspberry/
    └── status         ← Boot do Raspberry (retained)
```

### Tópico 1: Leitura (por sensor)

**Tópico:** `casa/caixa_agua/leitura/{sensor_id}`

**Exemplos:**
- `casa/caixa_agua/leitura/1`
- `casa/caixa_agua/leitura/2`
- `casa/caixa_agua/leitura/3`

**Publicação (Concentrador):**

```cpp
String topic = String(MQTT_TOPIC_BASE_LEITURA) + "/" + sensorId;
mqttClient.publish(topic.c_str(), jsonStr.c_str());
```

**Assinatura (Raspberry Pi - Python):**

```python
MQTT_TOPIC = "casa/caixa_agua/leitura/+"

def on_connect(client, userdata, flags, rc):
    if rc == 0:
        client.subscribe(MQTT_TOPIC)
```

**Nota:** O caractere `+` é um wildcard MQTT que corresponde a qualquer valor em um nível do tópico.

**Payload de Exemplo:**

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

**Descrição dos Campos:**

| Campo | Tipo | Descrição |
|---|---|---|
| `timestamp` | integer | Unix timestamp (segundos desde 01/01/1970) |
| `sensor_id` | integer | Identificador do sensor (1-255) |
| `distancia_cm` | float | Distância medida pelo ultrassom (cm) |
| `volume_litros` | float | Volume calculado de água (L) |
| `percentual` | float | Percentual de preenchimento (0-100) |
| `status` | string | Status: "cheia", "normal", "baixo", "critico" |
| `tensao_bateria_v` | float | Tensão da bateria (V) |

**Características:**
- Publicação a cada ciclo do sensor (configurável)
- Um tópico por sensor (facilita dashboards)
- JSON estruturado com nomes claros
- QoS 0 (não requer confirmação)
- Sem retain (cada leitura é independente)

---

### Tópico 2: Configuração

**Tópico:** `casa/caixa_agua/config/set`

**Publicação (Usuário via MQTT Explorer):**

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

**Assinatura (Concentrador):**

```cpp
mqttClient.subscribe(MQTT_TOPIC_CONFIG);
```

**Descrição dos Campos:**

| Campo | Tipo | Descrição |
|---|---|---|
| `sensorId` | integer | ID do sensor a ser configurado (obrigatório) |
| `formato` | integer | 0=Retangular, 1=Cilíndrica, 2=Cônica |
| `diametroSuperiorCm` | float | Diâmetro da boca da caixa (cm) |
| `diametroInferiorCm` | float | Diâmetro da base da caixa (cm) |
| `alturaMaxCm` | float | Distância sensor→fundo (caixa vazia) |
| `alturaMinCm` | float | Distância sensor→água (caixa cheia) |
| `sleepTimeSec` | integer | Tempo de deep sleep (segundos) |
| `numLeituras` | integer | Número de leituras para média |

**Callback no Concentrador:**

```cpp
void mqttCallback(char* topic, byte* payload, unsigned int length) {
  String topicStr = String(topic);
  
  if (topicStr == MQTT_TOPIC_CONFIG) {
    JsonDocument doc;
    DeserializationError error = deserializeJson(doc, payload, length);
    
    if (error) {
      Serial.printf("[MQTT] Erro JSON: %s\n", error.c_str());
      return;
    }
    
    uint8_t sensorId = doc["sensorId"] | 0;
    if (sensorId == 0) {
      Serial.println("[MQTT] ERRO: sensorId obrigatorio!");
      return;
    }
    
    CaixaPerfil perfil = carregarPerfil(sensorId);
    
    // Atualiza apenas campos presentes no JSON
    if (doc.containsKey("formato"))             perfil.formato = doc["formato"];
    if (doc.containsKey("diametroSuperiorCm"))  perfil.diametroSuperiorCm = doc["diametroSuperiorCm"];
    if (doc.containsKey("diametroInferiorCm"))  perfil.diametroInferiorCm = doc["diametroInferiorCm"];
    if (doc.containsKey("alturaMaxCm"))         perfil.alturaMaxCm = doc["alturaMaxCm"];
    if (doc.containsKey("alturaMinCm"))         perfil.alturaMinCm = doc["alturaMinCm"];
    if (doc.containsKey("sleepTimeSec"))        perfil.sleepTimeSec = doc["sleepTimeSec"].as<uint32_t>();
    if (doc.containsKey("numLeituras"))         perfil.numLeituras = doc["numLeituras"].as<uint8_t>();
    
    salvarPerfil(perfil);
    Serial.println("[NVS] Perfil salvo com sucesso");
  }
}
```

**Características:**
- Enviado pelo usuário via MQTT Explorer ou dashboard
- Concentrador assina e processa
- Salva no NVS (memória não volátil) do ESP32
- Permite configurar múltiplos sensores independentemente
- QoS 1 (garante entrega)

---

### Tópico 3: Status (Retained)

**Tópico:** `casa/caixa_agua/status/{sensor_id}`

**Exemplos:**
- `casa/caixa_agua/status/1`
- `casa/caixa_agua/status/2`
- `casa/caixa_agua/status/3`

**Publicação (Concentrador):**

```cpp
String statusTopic = String(MQTT_TOPIC_STATUS) + "/" + sensorId;
mqttClient.publish(statusTopic.c_str(), status.c_str(), true);  // retain = true
```

**Payload de Exemplo:**

```
"normal"
```

**Valores possíveis:**
- `"cheia"` - Nível acima de 90%
- `"normal"` - Nível entre 50% e 90%
- `"baixo"` - Nível entre 20% e 50%
- `"critico"` - Nível abaixo de 20%

**Características:**
- Mensagem **retained** (broker guarda a última mensagem)
- Atualizado apenas quando há mudança de status
- Ideal para dashboards que mostram estado atual
- Qualquer cliente que se inscrever recebe imediatamente o último valor
- Payload simples (string) para economizar banda

---

### Tópico 4: Boot do Raspberry

**Tópico:** `casa/raspberry/status`

**Publicação (Raspberry Pi no boot):**

```python
payload = {
    "timestamp": int(time.time()),
    "hostname": socket.gethostname(),
    "ip_local": get_ip_local(),
    "ip_publico": get_ip_publico(),
    "uptime": get_uptime(),
    "sistema": get_versao_sistema(),
    "status": "online",
    "mensagem": "Raspberry Pi iniciou com sucesso"
}

client.publish("casa/raspberry/status", json.dumps(payload), retain=True)
```

**Payload de Exemplo:**

```json
{
  "timestamp": 1784278226,
  "hostname": "DietPi",
  "ip_local": "192.168.1.50",
  "ip_publico": "203.0.113.45",
  "uptime": "0h 5min",
  "sistema": "DietPi GNU/Linux 9 (bookworm)",
  "status": "online",
  "mensagem": "Raspberry Pi iniciou com sucesso"
}
```

**Características:**
- Mensagem **retained**
- Publicada no boot do Raspberry Pi
- Útil para monitorar reinicializações (quedas de energia)
- Contém informações úteis para diagnóstico remoto

---

## 💾 Fila Offline (LittleFS)

Quando o concentrador está offline (sem internet), as mensagens MQTT são salvas no LittleFS e processadas quando a conexão volta.

### Salvando na Fila

```cpp
void salvarLeituraNaFila(JsonDocument& doc) {
  File file = LittleFS.open("/queue.jsonl", "a");
  if (!file) return;
  
  String jsonLine;
  serializeJson(doc, jsonLine);
  file.println(jsonLine);
  file.close();
  
  Serial.println("[LITTLEFS] Leitura salva na fila");
}
```

### Processando a Fila

```cpp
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
        
        if (mqttClient.publish(topic.c_str(), line.c_str())) {
          count++;
        }
      }
    }
  }
  
  file.close();
  LittleFS.remove("/queue.jsonl");
  Serial.printf("[LITTLEFS] %d leituras enviadas da fila\n", count);
}
```

### Fluxo Offline

```
1. Sensor envia dados ao concentrador
   │
2. Concentrador tenta publicar no MQTT
   │
3. Verifica: WiFi conectado? MQTT conectado?
   │
   ├── SIM → Publica normalmente + processa fila
   │
   └── NÃO → Salva no LittleFS (/queue.jsonl)
              │
              └── Entra em deep sleep
                  │
                  └── Próximo ciclo: tenta novamente
                      │
                      ├── Se online → publica tudo da fila
                      │
                      └── Se offline → adiciona mais à fila
```

**Formato do arquivo de fila:**

```jsonl
{"timestamp":1784179351,"sensor_id":1,"distancia_cm":48.16,"volume_litros":682.5,"percentual":74.0,"status":"normal","tensao_bateria_v":3.85}
{"timestamp":1784179366,"sensor_id":1,"distancia_cm":47.89,"volume_litros":685.2,"percentual":74.5,"status":"normal","tensao_bateria_v":3.84}
{"timestamp":1784179381,"sensor_id":1,"distancia_cm":48.02,"volume_litros":683.9,"percentual":74.2,"status":"normal","tensao_bateria_v":3.84}
```

**Características:**
- Formato JSONL (uma mensagem JSON por linha)
- Fácil de processar linha por linha
- Persistência entre reboots
- Limpo automaticamente após processamento bem-sucedido

---

## 🔐 Segurança na Comunicação

### TLS no MQTT

```cpp
WiFiClientSecure wifiClient;
wifiClient.setInsecure();  // Ignora verificação de certificado
```

**Nota:** `setInsecure()` é usado para simplificar, mas em produção recomenda-se:
- Baixar certificado do broker
- Usar `wifiClient.setCACert(certificate)`
- Validar cadeia de certificados

### Credenciais Fortes

**Nunca fazer:**
```cpp
// ❌ ERRADO - Hardcoded no código
const char* MQTT_USER = "admin";
const char* MQTT_PASSWORD = "123456";
```

**Fazer:**
```cpp
// ✅ CORRETO - Em arquivo secrets.h (não vai para o GitHub)
#include "secrets.h"

// secrets.h:
// const char* MQTT_USER = "usuario_forte";
// const char* MQTT_PASSWORD = "senha_complexa_123!@#";
```

### NRF24L01+ (Sem Criptografia Nativa)

O NRF24L01+ não tem criptografia embutida. Para produção, considere:

**Opção 1: AES-128 Software**
```cpp
#include <AESLib.h>

void encryptPayload(uint8_t* data, size_t len, uint8_t* key) {
  aes128_enc_single(key, data);
}
```

**Opção 2: Chave Simples (XOR)**
```cpp
void xorEncrypt(uint8_t* data, size_t len, uint8_t key) {
  for (size_t i = 0; i < len; i++) {
    data[i] ^= key;
  }
}
```

**Opção 3: Usar NRF24L01+ com Criptografia Hardware**
- Existem módulos com criptografia embutida
- Mais seguros, porém mais caros

---

## 📊 Comparação entre os Protocolos

| Característica | NRF24L01+ | MQTT over TLS |
|---|---|---|
| **Alcance** | Até 1100m (local) | Global (via internet) |
| **Dependência de internet** | Não | Sim |
| **Consumo de energia** | Baixo (~120mA TX) | Alto (Wi-Fi ~150mA) |
| **Latência** | Milissegundos | 100ms-2s (depende da internet) |
| **Segurança** | Nenhuma (dados em claro) | TLS (criptografado) |
| **Escalabilidade** | Até 6 dispositivos | Milhares de dispositivos |
| **Custo operacional** | Zero | Broker gratuito até 100 conexões |
| **Confiabilidade** | Alta (AutoAck + CRC) | Alta (QoS + broker gerenciado) |
| **Complexidade** | Alta (endereços, pipes) | Média (tópicos, JSON) |
| **Ideal para** | Sensores com bateria | Backend e dashboards |

---

## 🔍 Troubleshooting de Comunicação

### Problema: NRF24 não inicializa

**Sintoma:** `radio.begin()` retorna false

**Soluções:**
1. Verificar fiação (CE, CSN, SCK, MOSI, MISO)
2. Adicionar capacitor 100µF entre VCC e GND do NRF24
3. Verificar alimentação 3.3V estável
4. Testar com fios mais curtos (<10cm)
5. Trocar o módulo NRF24 (pode estar defeituoso)

### Problema: Sensor envia mas concentrador não recebe

**Sintoma:** Sensor publica mas concentrador não processa

**Soluções:**
1. Verificar se os endereços estão corretos (5 bytes)
2. Verificar se o canal é o mesmo (channel 76)
3. Verificar se o concentrador está escutando no pipe correto
4. Aumentar potência: `radio.setPALevel(RF24_PA_MAX)`
5. Diminuir velocidade: `radio.setDataRate(RF24_250KBPS)`
6. Aproximar os dispositivos para teste

### Problema: MQTT rc=5 (Not Authorized)

**Sintoma:** Conexão MQTT recusada com código 5

**Solução:** Credenciais incorretas
- Verificar usuário e senha no broker
- Atualizar `secrets.h` com credenciais corretas
- Verificar se a conta no broker está ativa

### Problema: Mensagens MQTT não chegam ao Raspberry

**Sintoma:** Concentrador publica mas Raspberry não recebe

**Soluções:**
1. Verificar se o tópico está correto (incluindo wildcards)
2. Verificar se o listener Python está rodando: `systemctl status listener`
3. Ver logs: `journalctl -u listener.service -f`
4. Testar com MQTT Explorer para ver se as mensagens chegam no broker
5. Verificar credenciais do MQTT no script Python

### Problema: Fila offline não processa

**Sintoma:** Mensagens ficam presas no LittleFS

**Soluções:**
1. Verificar se o Wi-Fi está conectado
2. Verificar se o MQTT está conectado
3. Verificar espaço no LittleFS: `LittleFS.totalBytes() - LittleFS.usedBytes()`
4. Limpar fila manualmente: `LittleFS.remove("/queue.jsonl")`

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código fonte do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns