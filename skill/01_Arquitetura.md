# Arquitetura do Sistema de Monitoramento de Caixa D'Água

## 🎯 Visão Geral

Sistema IoT completo para monitoramento de nível de água em caixas d'água residenciais ou comerciais, composto por 4 camadas principais que trabalham em conjunto para coletar, processar, armazenar e visualizar dados em tempo real.

## 🏗️ Divisão do Projeto em Camadas

### Camada 1: Sensoriamento (ESP32 Sensor)

**Função:** Coletar dados físicos do ambiente e transmitir via RF.

**Componentes:**
- ESP32 (microcontrolador principal)
- JSN-SR04M (sensor ultrassônico impermeável)
- NRF24L01+ PA LNA (módulo de comunicação RF)
- Divisor de tensão para medição de bateria

**Responsabilidades:**
- Medir distância até a superfície da água
- Calcular tensão da bateria
- Aplicar filtro de leituras (descarte de outliers)
- Gerenciar deep sleep para economia de energia
- Solicitar configurações ao concentrador
- Enviar dados processados ao concentrador

**Características:**
- Baixo consumo de energia (deep sleep entre medições)
- Filtro estatístico (média de 5 leituras)
- Protocolo bidirecional com concentrador
- Configuração dinâmica recebida via RF

---

### Camada 2: Gateway (ESP32 Concentrador)

**Função:** Receber dados dos sensores, processar e publicar na nuvem.

**Componentes:**
- ESP32 (microcontrolador principal)
- NRF24L01+ PA LNA (comunicação RF local)
- Wi-Fi (conectividade com internet)
- LittleFS (sistema de arquivos para fila offline)
- NVS (memória não volátil para configurações)

**Responsabilidades:**
- Escutar mensagens dos sensores via NRF24L01+
- Processar geometria da caixa (cálculo de volume)
- Determinar status (cheia, normal, baixo, crítico)
- Publicar dados no broker MQTT
- Enviar configurações aos sensores
- Gerenciar fila offline (LittleFS)
- Enviar alertas inteligentes (apenas na descida)

**Características:**
- Suporte a múltiplos sensores (até 6 simultâneos)
- Cálculos geométricos complexos (cilindro, retangular, tronco de cone)
- Fila de mensagens quando offline
- Reconexão automática ao MQTT
- Alertas inteligentes (apenas quando nível está baixando)

---

### Camada 3: Backend (Raspberry Pi)

**Função:** Receber dados MQTT e armazenar persistentemente.

**Componentes:**
- Raspberry Pi 3B+ (ou superior)
- DietPi (sistema operacional otimizado)
- Python 3 (scripts de escuta)
- SQLite (banco de dados relacional)
- systemd (gerenciamento de serviços)

**Serviços:**
- `mqtt_listener.service` - Escuta MQTT e salva no SQLite
- `boot_notifier.service` - Notifica quando o Raspberry inicia

**Responsabilidades:**
- Escutar tópicos MQTT continuamente
- Persistir dados no SQLite
- Notificar boot do sistema via MQTT
- Manter histórico completo de leituras

**Características:**
- Baixo consumo de recursos
- Armazenamento persistente local
- Logs detalhados via journalctl
- Reinicialização automática de serviços

---

### Camada 4: Visualização (Grafana)

**Função:** Exibir dados de forma visual e intuitiva.

**Componentes:**
- Grafana (servidor de dashboards)
- Plugin SQLite (frser-sqlite-datasource)
- Nginx (servidor web, opcional)

**Painéis Implementados:**
- Gauge (medidor circular de nível)
- Stat (valor atual em destaque)
- Time series (gráfico de linha histórico)
- Table (tabela de leituras recentes)
- Monitor de bateria

**Características:**
- Interface web responsiva
- Acesso remoto (via DuckDNS + port forwarding)
- Queries SQL flexíveis
- Temas personalizáveis

---

## 🌐 Infraestrutura de Comunicação

```
┌─────────────────────────────────────────────────────────────────┐
│                        RESIDÊNCIA                               │
│                                                                 │
│   ┌─────────────────┐         ┌─────────────────┐              │
│   │  Sensor ESP32   │         │  Sensor ESP32   │              │
│   │  (JSN-SR04M +   │         │  (JSN-SR04M +   │              │
│   │   NRF24L01+)    │         │   NRF24L01+)    │              │
│   └────────┬────────┘         └────────┬────────┘              │
│            │                            │                       │
│            │  NRF24L01+ (Canal 76)      │                       │
│            │  RF 2.4GHz - Local         │                       │
│            └────────────┬───────────────┘                       │
│                         ▼                                       │
│            ┌─────────────────────────┐                         │
│            │   Concentrador ESP32    │                         │
│            │   (NRF24L01+ + Wi-Fi)   │                         │
│            └────────────┬────────────┘                         │
│                         │                                       │
└─────────────────────────┼───────────────────────────────────────┘
                          │
                          │ MQTT over TLS (porta 8883)
                          │ Internet
                          ▼
            ┌─────────────────────────┐
            │    HiveMQ Cloud         │
            │    (Broker MQTT)        │
            └────────────┬────────────┘
                         │
                         │ MQTT over TLS
                         │ Internet
                         ▼
┌─────────────────────────────────────────────────────────────────┐
│                        RESIDÊNCIA                               │
│                                                                 │
│            ┌─────────────────────────┐                         │
│            │    Raspberry Pi         │                         │
│            │    (Python + SQLite)    │                         │
│            └────────────┬────────────┘                         │
│                         │                                       │
│                         │ SQLite (Local)                        │
│                         ▼                                       │
│            ┌─────────────────────────┐                         │
│            │      Grafana            │                         │
│            │    (Dashboard Web)      │                         │
│            └─────────────────────────┘                         │
│                         │                                       │
└─────────────────────────┼───────────────────────────────────────┘
                          │
                          │ HTTP (porta 3001)
                          │ Internet (DuckDNS)
                          ▼
            ┌─────────────────────────┐
            │   Acesso Remoto         │
            │   (Navegador/Celular)   │
            └─────────────────────────┘
```

---

## 🔄 Fluxo de Dados

### Fluxo Normal (Online)

```
1. Sensor acorda (timer de deep sleep)
   │
2. Sensor pede configuração ao concentrador via NRF24L01+
   │
3. Concentrador responde com configurações (sleep time, num leituras)
   │
4. Sensor faz leituras (5x ultrassônico + bateria)
   │
5. Sensor aplica filtro estatístico (descarta outliers)
   │
6. Sensor envia dados ao concentrador via NRF24L01+
   │
7. Concentrador processa (calcula volume, percentual, status)
   │
8. Concentrador publica no MQTT (tópico por sensor)
   │
9. Raspberry Pi recebe mensagem MQTT
   │
10. Python salva no SQLite
    │
11. Grafana exibe dados no dashboard
    │
12. Sensor entra em deep sleep
```

### Fluxo Offline (Sem Internet)

```
1. Passos 1-6 iguais ao fluxo normal
   │
2. Concentrador tenta publicar no MQTT → FALHA
   │
3. Concentrador salva mensagem no LittleFS (fila)
   │
4. Concentrador entra em deep sleep
   │
5. Próximo ciclo: Concentrador tenta publicar novamente
   │
6. Se online: Publica mensagem atual + processa fila
   │
7. Se offline: Repete passo 3
```

---

## 📊 Tópicos MQTT

### Tópicos de Leitura (por sensor)

```
casa/caixa_agua/leitura/1
casa/caixa_agua/leitura/2
casa/caixa_agua/leitura/3
```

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

**Características:**
- Publicação a cada ciclo do sensor (configurável)
- Um tópico por sensor (facilita dashboards)
- JSON estruturado com nomes claros

---

### Tópico de Configuração

```
casa/caixa_agua/config/set
```

**Payload de Exemplo:**
```json
{
  "sensorId": 1,
  "formato": 1,
  "diametroSuperiorCm": 138.0,
  "alturaMaxCm": 70.0,
  "alturaMinCm": 10.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

**Características:**
- Enviado pelo usuário via MQTT Explorer
- Concentrador assina e processa
- Salva no NVS do ESP32
- Permite configurar múltiplos sensores independentemente
- Suporta diferentes tipos/formatos de caixa d'água

---

### Tópico de Status (Retained)

```
casa/caixa_agua/status/1
casa/caixa_agua/status/2
casa/caixa_agua/status/3
```

**Payload de Exemplo:**
```
"normal"
```

**Características:**
- Mensagem retained (fica disponível no broker)
- Atualizado a cada mudança de status
- Ideal para dashboards que mostram estado atual

---

### Tópico de Boot do Raspberry

```
casa/raspberry/status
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
- Mensagem retained
- Publicada no boot do Raspberry Pi
- Útil para monitorar reinicializações (quedas de energia)

---

## 💾 Armazenamento de Dados

### ESP32 Sensor (NVS)

**Dados armazenados:**
- Configurações recebidas do concentrador
- Contagem de boots
- Última configuração válida

**Capacidade:** ~20KB por sensor

---

### ESP32 Concentrador (NVS + LittleFS)

**NVS (Preferences):**
- Perfis de cada caixa (geometria, configurações)
- Último status de cada sensor (para alertas inteligentes)
- Configurações de rede

**LittleFS:**
- Fila de mensagens MQTT quando offline
- Formato: JSONL (uma mensagem por linha)
- Processada automaticamente quando volta online

---

### Raspberry Pi (SQLite)

**Tabela `leituras`:**
```sql
CREATE TABLE leituras (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    timestamp INTEGER NOT NULL,
    sensor_id INTEGER NOT NULL,
    distancia_cm REAL NOT NULL,
    volume_litros REAL NOT NULL,
    percentual REAL NOT NULL,
    status TEXT NOT NULL,
    tensao_bateria_v REAL,
    recebido_em DATETIME DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_sensor_tempo ON leituras(sensor_id, timestamp);
```

**Características:**
- Armazenamento local (privacidade total)
- Índice otimizado para queries por sensor e tempo
- Backup automático recomendável

---

## 🔐 Segurança

### Proteção de Credenciais
- Arquivo `secrets.h` separado (não vai para o GitHub)
- `.gitignore` configurado para ignorar arquivos sensíveis
- Template `secrets.example.h` para referência pública

### Comunicação Segura
- MQTT over TLS (porta 8883)
- Broker gerenciado (HiveMQ Cloud)
- Credenciais fortes (usuário/senha)

### Acesso Remoto
- DuckDNS (domínio dinâmico gratuito)
- Port forwarding no roteador
- Senha forte no Grafana

---

## 📈 Escalabilidade

### Adicionar Mais Sensores
1. Gravar código no novo ESP32 (mudar `sensorId` e endereço NRF24)
2. Enviar configuração via MQTT para o novo `sensorId`
3. Duplicar painéis no Grafana (filtrar por `sensor_id`)

### Adicionar Mais Caixas
1. Criar novo perfil no NVS do concentrador
2. Configurar geometria via MQTT
3. Sistema já suporta até 6 sensores simultâneos

### Possíveis Expansões Futuras
- Alertas por e-mail (integrar com SMTP)
- Controle de bomba d'água (GPIO no concentrador)
- Previsão de consumo (machine learning no Raspberry)
- Integração com Home Assistant (via MQTT)
- Múltiplos Raspberry Pi (alta disponibilidade)

---

## 🎯 Resumo Técnico

| Componente | Tecnologia | Função |
|---|---|---|
| Sensor | ESP32 + NRF24L01+ + JSN-SR04M | Coleta dados físicos |
| Concentrador | ESP32 + NRF24L01+ + Wi-Fi | Gateway e processamento |
| Backend | Raspberry Pi + Python + SQLite | Armazenamento persistente |
| Frontend | Grafana + Plugin SQLite | Visualização |
| Broker | HiveMQ Cloud (MQTT over TLS) | Mensageria na nuvem |
| Comunicação Local | NRF24L01+ (2.4GHz, canal 76) | RF entre sensores e concentrador |
| Comunicação Remota | MQTT over TLS (porta 8883) | Internet segura |

---

## 📚 Arquivos Relacionados

- [02_Hardware.md](02_Hardware.md) - Detalhamento de hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Especificações dos protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas utilizadas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código fonte do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python do Raspberry
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns e soluções