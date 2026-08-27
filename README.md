# 💧 Sistema de Monitoramento de Caixa D'Água

> Sistema IoT completo para monitoramento em tempo real do nível de água em caixas d'água residenciais e comerciais, com dashboard profissional, alertas inteligentes e histórico de dados.

![Status](https://img.shields.io/badge/status-em%20desenvolvimento-green)
![Versão](https://img.shields.io/badge/versão-1.0.0-blue)
![ESP32](https://img.shields.io/badge/ESP32-Compatible-orange)
![Raspberry Pi](https://img.shields.io/badge/Raspberry%20Pi-3B%2B-red)
![License](https://img.shields.io/badge/license-MIT-purple)
![Python](https://img.shields.io/badge/Python-3.7%2B-blue)
![MQTT](https://img.shields.io/badge/MQTT-3.1.1-green)

---

## 📋 Índice

- [Visão Geral](#-visão-geral)
- [Características](#-características)
- [Arquitetura](#-arquitetura)
- [Hardware Necessário](#-hardware-necessário)
- [Instalação](#-instalação)
- [Configuração](#-configuração)
- [Uso](#-uso)
- [Screenshots](#-screenshots)
- [Estrutura do Projeto](#-estrutura-do-projeto)
- [Documentação Detalhada](#-documentação-detalhada)
- [Roadmap](#-roadmap)
- [Contribuindo](#-contribuindo)
- [Licença](#-licença)
- [Agradecimentos](#-agradecimentos)
- [Contato](#-contato)

---

## 🎯 Visão Geral

Este projeto implementa um sistema completo de monitoramento de nível de água usando ESP32, sensores ultrassônicos, comunicação RF (NRF24L01+), MQTT e um dashboard profissional no Grafana.

O sistema é capaz de:
- Medir o nível de água em caixas de diferentes formatos (retangular, cilíndrica, cônica)
- Calcular o volume real considerando a geometria da caixa
- Enviar dados via RF para um concentrador
- Publicar dados na nuvem via MQTT
- Armazenar histórico no Raspberry Pi
- Exibir dashboards em tempo real
- Enviar alertas inteligentes quando o nível está baixando

---

## ✨ Características

### 🎯 Funcionalidades Principais

- ✅ **Monitoramento em tempo real** do nível de água
- ✅ **Cálculo preciso de volume** considerando geometria da caixa
- ✅ **Suporte a múltiplos formatos**: retangular, cilíndrico e cônico (tronco de cone)
- ✅ **Suporte a múltiplos sensores** (até 6 simultâneos)
- ✅ **Alertas inteligentes** (apenas quando o nível está baixando)
- ✅ **Dashboard profissional** no Grafana com gráficos interativos
- ✅ **Histórico completo** de leituras no SQLite
- ✅ **Monitoramento de bateria** dos sensores
- ✅ **Sistema resiliente** com fila offline (LittleFS)
- ✅ **Comunicação segura** com MQTT over TLS
- ✅ **Proteção de credenciais** com arquivo `secrets.h`
- ✅ **Notificação de boot** do Raspberry Pi
- ✅ **Backup automático** do banco de dados

### 🔧 Características Técnicas

- **Deep sleep** no ESP32 para economia de bateria (até 27 dias com bateria 3000mAh)
- **Filtro de leituras** com descarte de outliers
- **Reconexão automática** de Wi-Fi e MQTT
- **Configuração dinâmica** via MQTT (sem necessidade de regravar firmware)
- **Canal RF fixo** (76) para evitar interferência com Wi-Fi
- **Logs detalhados** para troubleshooting

---

## 🏗️ Arquitetura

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
│                                                                 │
└─────────────────────────────────────────────────────────────────┘
```

### Fluxo de Dados

1. **Sensor** acorda do deep sleep e mede distância + bateria
2. **Sensor** envia dados ao **Concentrador** via NRF24L01+
3. **Concentrador** calcula volume, percentual e status
4. **Concentrador** publica no broker MQTT (HiveMQ Cloud)
5. **Raspberry Pi** recebe via MQTT e salva no SQLite
6. **Grafana** exibe dados em tempo real no dashboard

---

## 🔧 Hardware Necessário

### Sensor ESP32 (por unidade)

| Componente | Quantidade | Descrição |
|---|---|---|
| ESP32 DevKit V1 (38 pinos) | 1 | Microcontrolador principal |
| JSN-SR04M | 1 | Sensor ultrassônico impermeável |
| NRF24L01+ PA LNA | 1 | Módulo RF de longo alcance |
| Capacitor 100µF 16V | 1 | Estabilização do NRF24 |
| Resistor 4.7kΩ | 1 | Divisor de tensão ECHO |
| Resistor 9.4kΩ (ou 10kΩ) | 1 | Divisor de tensão ECHO |
| Resistor 10kΩ | 2 | Divisor de tensão bateria |
| Caixa plástica IP65 | 1 | Proteção contra umidade |

### Concentrador ESP32

| Componente | Quantidade | Descrição |
|---|---|---|
| ESP32 DevKit V1 (38 pinos) | 1 | Microcontrolador principal |
| NRF24L01+ PA LNA | 1 | Módulo RF de longo alcance |
| Capacitor 100µF 16V | 1 | Estabilização do NRF24 |
| Cabo USB + fonte 5V 2A | 1 | Alimentação contínua |

### Backend

| Componente | Quantidade | Descrição |
|---|---|---|
| Raspberry Pi 3B+ (ou 4B) | 1 | Servidor local |
| Cartão SD 32GB Classe 10 | 1 | Armazenamento |
| Fonte oficial 5V 2.5A | 1 | Alimentação estável |
| Case com dissipador | 1 | Proteção térmica |

### Custo Estimado

- **Sensor:** R$ 120 - 165 (por unidade)
- **Concentrador:** R$ 95 - 135
- **Backend:** R$ 360 - 560
- **Total (1 sensor + concentrador + backend):** R$ 575 - 860

---

## 🚀 Instalação

### Pré-requisitos

**Software:**
- Arduino IDE (com bibliotecas ESP32)
- DietPi ou Raspberry Pi OS
- Conta no HiveMQ Cloud (gratuita)

**Bibliotecas Arduino:**
```
RF24 (por TMRh20)
PubSubClient (por Nick O'Leary)
ArduinoJson (por Benoit Blanchon)
```

### Passo 1: Configurar o Broker MQTT

1. Criar conta em [HiveMQ Cloud](https://www.hivemq.com/cloud/)
2. Criar um cluster gratuito
3. Criar credenciais de acesso (usuário/senha)
4. Anotar o endereço do cluster

### Passo 2: Configurar o Sensor ESP32

1. Clonar este repositório:
```bash
git clone https://github.com/seu-usuario/caixa-agua-monitor.git
```

2. Copiar `secrets.example.h` para `secrets.h`:
```bash
cd caixa-agua-monitor/sensor/sensor_v1/
cp secrets.example.h secrets.h
```

3. Editar `secrets.h` com suas configurações:
```cpp
const uint8_t SENSOR_ID = 1;
```

4. Editar `sensor_v1.ino` e configurar o endereço:
```cpp
const uint8_t ENDERECO_ESTE_SENSOR[] = "SNS01";
```

5. Gravar no ESP32 via Arduino IDE

### Passo 3: Configurar o Concentrador ESP32

1. Copiar `secrets.example.h` para `secrets.h`:
```bash
cd ../concentrador/concentrador_v1/
cp secrets.example.h secrets.h
```

2. Editar `secrets.h` com suas credenciais:
```cpp
const char* WIFI_SSID     = "sua_rede_wifi";
const char* WIFI_PASSWORD = "sua_senha_wifi";
const char* MQTT_HOST     = "seu-cluster.hivemq.com";
const int   MQTT_PORT     = 8883;
const char* MQTT_USER     = "seu_usuario";
const char* MQTT_PASSWORD = "sua_senha_mqtt";
```

3. Gravar no ESP32 via Arduino IDE

### Passo 4: Configurar o Raspberry Pi

1. Instalar DietPi no Raspberry Pi
2. Conectar via SSH:
```bash
ssh root@<IP_DO_RASPBERRY>
```

3. Instalar dependências:
```bash
# Via dietpi-software
dietpi-software
# Marcar: Python 3 (110), SQLite (164), Grafana (114)

# Via apt
apt install python3-paho-mqtt -y
```

4. Criar estrutura de pastas:
```bash
mkdir -p /opt/caixa_agua
cd /opt/caixa_agua
```

5. Copiar scripts Python:
```bash
# Copiar mqtt_listener.py e boot_notifier.py
# (veja documentação detalhada em docs/08_Backend_Code.md)
```

6. Criar banco de dados:
```bash
sqlite3 caixa_agua.db << 'EOF'
CREATE TABLE IF NOT EXISTS leituras (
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
CREATE INDEX IF NOT EXISTS idx_sensor_tempo ON leituras(sensor_id, timestamp);
.quit
EOF
```

7. Configurar serviços systemd:
```bash
# Criar arquivos de serviço
# (veja documentação detalhada em docs/08_Backend_Code.md)

systemctl daemon-reload
systemctl enable mqtt_listener.service
systemctl enable boot_notifier.service
systemctl start mqtt_listener.service
systemctl start boot_notifier.service
```

### Passo 5: Configurar o Grafana

1. Instalar plugin SQLite:
```bash
grafana-cli --homepath /usr/share/grafana plugins install frser-sqlite-datasource
systemctl restart grafana-server
```

2. Acessar Grafana: `http://<IP_DO_RASPBERRY>:3001`
3. Login: `admin` / `admin` (trocar senha)
4. Adicionar Data Source SQLite com path: `/opt/caixa_agua/caixa_agua.db`
5. Importar dashboards (veja `docs/09_Grafana.md`)

---

## ⚙️ Configuração

### Configurar Sensor via MQTT

Enviar JSON no tópico `casa/caixa_agua/config/set`:

**Fortlev 1000L (Cônica):**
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

**Caixa Retangular:**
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

### Formatos de Caixa Suportados

| Código | Formato | Descrição |
|---|---|---|
| 0 | Retangular | Caixa com base retangular |
| 1 | Cilíndrica | Caixa com base circular uniforme |
| 2 | Cônica | Caixa mais larga em cima (Fortlev, Tigre) |

---

## 📖 Uso

### Monitorar Dados em Tempo Real

1. Acessar Grafana: `http://<IP_DO_RASPBERRY>:3001`
2. Visualizar dashboards com:
   - Medidor de nível atual
   - Gráfico histórico de volume
   - Status atual (cheia/normal/baixo/crítico)
   - Monitor de bateria

### Verificar Logs

**Concentrador ESP32:**
- Abrir Serial Monitor no Arduino IDE (115200 baud)

**Raspberry Pi:**
```bash
# Logs do listener MQTT
journalctl -u mqtt_listener.service -f

# Logs do boot notifier
journalctl -u boot_notifier.service -f
```

### Backup do Banco de Dados

```bash
# Backup manual
sqlite3 /opt/caixa_agua/caixa_agua.db ".backup /tmp/backup.db"

# Backup automático (já configurado via cron)
# Executa diariamente às 3h da manhã
```

---

## 📸 Screenshots

### Dashboard Principal

<!-- Adicione screenshots reais do seu dashboard aqui -->
![Dashboard Principal](docs/images/dashboard_principal.png)
*Dashboard principal com medidor de nível, gráfico histórico e status*

### Gráfico de Histórico

<!-- Adicione screenshots reais do seu dashboard aqui -->
![Gráfico Histórico](docs/images/grafico_historico.png)
*Evolução do volume de água ao longo do tempo*

### Monitor de Bateria

<!-- Adicione screenshots reais do seu dashboard aqui -->
![Monitor Bateria](docs/images/monitor_bateria.png)
*Monitoramento da tensão da bateria dos sensores*

### Hardware Montado

<!-- Adicione fotos reais do seu hardware aqui -->
![Sensor Montado](docs/images/sensor_montado.jpg)
*Sensor ESP32 montado na tampa da caixa d'água*

---

## 📁 Estrutura do Projeto

```
caixa-agua-monitor/
├── README.md                           ← Este arquivo
├── .gitignore                          ← Ignora arquivos sensíveis
│
├── sensor/
│   └── sensor_v1/
│       ├── sensor_v1.ino              ← Código do sensor ESP32
│       ├── secrets.h                  ← ⚠️ NÃO vai para o GitHub
│       └── secrets.example.h          ← Template público
│
├── concentrador/
│   └── concentrador_v1/
│       ├── concentrador_v1.ino        ← Código do concentrador ESP32
│       ├── secrets.h                  ← ⚠️ NÃO vai para o GitHub
│       └── secrets.example.h          ← Template público
│
├── backend/
│   ├── mqtt_listener.py               ← Listener MQTT (Raspberry Pi)
│   ├── boot_notifier.py               ← Notificador de boot
│   ├── backup.sh                      ← Script de backup automático
│   ├── health_check.sh                ← Script de health check
│   ├── mqtt_listener.service          ← Serviço systemd
│   └── boot_notifier.service          ← Serviço systemd
│
└── docs/
    ├── 01_Arquitetura.md              ← Divisão do projeto
    ├── 02_Hardware.md                 ← Hardwares e pinagem
    ├── 03_Protocolos.md               ← Protocolos de comunicação
    ├── 04_Calculos.md                 ← Fórmulas geométricas
    ├── 05_Seguranca.md                ← Boas práticas de segurança
    ├── 06_Sensor_Code.md              ← Código do sensor (detalhado)
    ├── 07_Concentrador_Code.md        ← Código do concentrador (detalhado)
    ├── 08_Backend_Code.md             ← Scripts Python (detalhado)
    ├── 09_Grafana.md                  ← Configuração do dashboard
    ├── 10_Troubleshooting.md          ← Problemas comuns e soluções
    └── images/                        ← Screenshots e fotos
        ├── dashboard_principal.png
        ├── grafico_historico.png
        ├── monitor_bateria.png
        └── sensor_montado.jpg
```

---

## 📚 Documentação Detalhada

Para documentação completa e detalhada de cada componente, consulte a pasta `docs/`:

| Arquivo | Descrição |
|---|---|
| [01_Arquitetura.md](docs/01_Arquitetura.md) | Divisão do projeto e infraestrutura |
| [02_Hardware.md](docs/02_Hardware.md) | Hardwares, pinagem e esquemas |
| [03_Protocolos.md](docs/03_Protocolos.md) | Protocolos NRF24L01+ e MQTT |
| [04_Calculos.md](docs/04_Calculos.md) | Fórmulas geométricas completas |
| [05_Seguranca.md](docs/05_Seguranca.md) | Boas práticas de segurança |
| [06_Sensor_Code.md](docs/06_Sensor_Code.md) | Código fonte do sensor |
| [07_Concentrador_Code.md](docs/07_Concentrador_Code.md) | Código fonte do concentrador |
| [08_Backend_Code.md](docs/08_Backend_Code.md) | Scripts Python do backend |
| [09_Grafana.md](docs/09_Grafana.md) | Configuração do dashboard |
| [10_Troubleshooting.md](docs/10_Troubleshooting.md) | Problemas comuns e soluções |

---

## 🗺️ Roadmap

### Versão 1.1 (Próxima)
- [ ] Integração com Home Assistant
- [ ] Controle de bomba d'água via GPIO
- [ ] Alertas por e-mail (SMTP)
- [ ] Suporte a criptografia AES-128 no NRF24

### Versão 1.2
- [ ] Previsão de consumo com machine learning
- [ ] Interface web para configuração (sem MQTT Explorer)
- [ ] Suporte a múltiplos Raspberry Pi (alta disponibilidade)
- [ ] Exportação de dados para CSV/Excel

### Versão 2.0
- [ ] App mobile nativo (React Native)
- [ ] Integração com assistentes de voz (Alexa, Google Assistant)
- [ ] Suporte a outros sensores (pressão, temperatura)
- [ ] Sistema de múltiplos usuários com permissões

---

## 🤝 Contribuindo

Contribuições são bem-vindas! Para contribuir:

1. **Fork** o projeto
2. Crie uma **branch** para sua feature (`git checkout -b feature/MinhaFeature`)
3. **Commit** suas mudanças (`git commit -m 'Adiciona MinhaFeature'`)
4. **Push** para a branch (`git push origin feature/MinhaFeature`)
5. Abra um **Pull Request**

### Diretrizes de Contribuição

- Siga o estilo de código existente
- Adicione comentários em português
- Atualize a documentação quando necessário
- Teste suas mudanças antes de submeter
- Não inclua credenciais ou informações sensíveis

### Reportando Bugs

Ao reportar bugs, inclua:
- Descrição clara do problema
- Passos para reproduzir
- Logs relevantes (Serial, journalctl)
- Configurações do sistema
- Screenshots se aplicável

---

## 📄 Licença

Este projeto está licenciado sob a **MIT License** - veja o arquivo [LICENSE](LICENSE) para detalhes.

```
MIT License

Copyright (c) 2026 Seu Nome

Permission is hereby granted, free of charge, to any person obtaining a copy
of this software and associated documentation files (the "Software"), to deal
in the Software without restriction, including without limitation the rights
to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
copies of the Software, and to permit persons to whom the Software is
furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice shall be included in all
copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
SOFTWARE.
```

---

## 🙏 Agradecimentos

Este projeto não seria possível sem as seguintes bibliotecas e serviços:

- **ESP32** - Microcontrolador incrível da Espressif
- **RF24** - Biblioteca NRF24L01+ por [TMRh20](https://github.com/nRF24/RF24)
- **PubSubClient** - Cliente MQTT por [Nick O'Leary](https://github.com/knolleary/pubsubclient)
- **ArduinoJson** - Parser JSON por [Benoit Blanchon](https://github.com/bblanchon/ArduinoJson)
- **HiveMQ** - Broker MQTT gratuito e confiável
- **Grafana** - Plataforma de visualização profissional
- **DietPi** - Sistema operacional leve para Raspberry Pi
- **SQLite** - Banco de dados robusto e eficiente

Agradecimentos especiais à comunidade open source que torna projetos como este possíveis!

---

## 📧 Contato

**Autor:** Seu Nome  
**Email:** seu.email@exemplo.com  
**GitHub:** [@seu-usuario](https://github.com/seu-usuario)

Para dúvidas, sugestões ou problemas:
- Abra uma **Issue** neste repositório
- Envie um **Pull Request** com melhorias
- Entre em contato por email

---

## ⭐ Se este projeto te ajudou...

Se este projeto foi útil para você, considere:
- Dar uma **⭐ estrela** no GitHub
- **Compartilhar** com outras pessoas
- **Contribuir** com melhorias
- **Reportar bugs** para ajudar a melhorar

---

## 📊 Estatísticas do Projeto

![GitHub stars](https://img.shields.io/github/stars/seu-usuario/caixa-agua-monitor?style=social)
![GitHub forks](https://img.shields.io/github/forks/seu-usuario/caixa-agua-monitor?style=social)
![GitHub watchers](https://img.shields.io/github/watchers/seu-usuario/caixa-agua-monitor?style=social)

---

<div align="center">

**Feito com 💧 e ❤️ para monitorar o que é mais precioso: a água**

[⬆ Voltar ao topo](#-sistema-de-monitoramento-de-caixa-dágua)

</div>