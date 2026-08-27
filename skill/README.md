# Sistema de Monitoramento de Caixa D'Água

## 🎯 Visão Geral

Sistema IoT completo para monitoramento de nível de água em caixas d'água residenciais/comerciais, com dashboard em tempo real, alertas inteligentes e histórico de dados.

## 🏗️ Componentes do Sistema

1. **Sensor ESP32** - Coleta dados de nível e bateria (1 sensor ativo atualmente, sistema escalável para até 6 sensores)
2. **Concentrador ESP32** - Processa dados e envia via MQTT
3. **Backend Raspberry Pi** - Recebe dados e armazena no SQLite
4. **Frontend Grafana** - Dashboard profissional com visualizações

## ✨ Funcionalidades

- ✅ Monitoramento em tempo real do nível de água
- ✅ Cálculo preciso de volume considerando geometria da caixa
- ✅ Suporte a caixas retangulares, cilíndricas e cônicas
- ✅ Alertas inteligentes (apenas quando nível está baixando)
- ✅ Dashboard profissional no Grafana
- ✅ Histórico completo de leituras
- ✅ Monitoramento de bateria dos sensores
- ✅ Sistema resiliente (fila offline, reconexão automática)
- ✅ Segurança (credenciais protegidas, TLS no MQTT)

## 📊 Dados Monitorados

- Volume de água (litros)
- Percentual de preenchimento
- Status (cheia, normal, baixo, crítico)
- Tensão da bateria
- Distância ultrassônica
- Timestamp de cada leitura

## 🚀 Tecnologias Utilizadas

- **Hardware:** ESP32, NRF24L01+ PA LNA, JSN-SR04M
- **Firmware:** Arduino IDE, C++
- **Backend:** Python 3, SQLite, systemd
- **Frontend:** Grafana
- **Comunicação:** NRF24L01+, MQTT (HiveMQ Cloud)
- **Armazenamento:** NVS (ESP32), SQLite (Raspberry Pi)

## 📁 Estrutura de Arquivos

projeto/
├── sensor/
│ └── sensor_v1/
│ ├── sensor_v1.ino
│ ├── secrets.h
│ └── secrets.example.h
├── concentrador/
│ └── concentrador_v1/
│ ├── concentrador_v1.ino
│ ├── secrets.h
│ └── secrets.example.h
├── backend/
│ ├── mqtt_listener.py
│ ├── boot_notifier.py
│ └── caixa_agua.db
└── documentacao/
└── (esta documentação)

## 🔧 Requisitos

### Hardware
- 1x ESP32 (concentrador)
- 1x ESP32 (sensor) - escalável para até 6 sensores
- 1x NRF24L01+ PA LNA (por sensor)
- 1x JSN-SR04M (ultrassônico) (por sensor)
- 1x Raspberry Pi 3B+ ou superior
- Capacitores 47-100µF (para NRF24)
- Resistores para divisor de tensão (ECHO)

### Software
- Arduino IDE (com bibliotecas RF24, PubSubClient, ArduinoJson)
- DietPi ou Raspberry Pi OS
- Python 3 com paho-mqtt
- Grafana com plugin SQLite
- HiveMQ Cloud (ou outro broker MQTT)

## 📖 Documentação Detalhada

- [01_Arquitetura.md](01_Arquitetura.md) - Divisão e infraestrutura
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do Grafana
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns

## 🎓 Aprendizados

Este projeto demonstra:
- Comunicação RF com NRF24L01+
- Deep sleep no ESP32 para economia de bateria
- Processamento de dados geométricos complexos
- Integração MQTT entre dispositivos
- Backend Python com SQLite
- Dashboard profissional com Grafana
- Boas práticas de segurança para IoT

## 📝 Licença

Este projeto é de código aberto e pode ser utilizado livremente para fins educacionais e pessoais.

## 🤝 Contribuições

Contribuições são bem-vindas! Sinta-se à vontade para melhorar o código, adicionar funcionalidades ou corrigir bugs.