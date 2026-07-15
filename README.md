# Sensor de caixa d'água

Projeto residencial para monitorar o volume de água disponível em uma caixa d'água usando ESP32, ESP-NOW, MQTT e uma Raspberry Pi para armazenamento e dashboard.

## Visão geral

O projeto está dividido em três módulos:

1. Sensores
   - ESP32 com sensor ultrassônico JSN-SR04M.
   - Leitura da distância e envio ao concentrador via ESP-NOW.
   - Deep sleep com configuração remota persistida em NVS.

2. Concentrador
   - ESP32 que recebe leituras dos sensores.
   - Calcula volume estimado e status da caixa.
   - Publica mensagens em MQTT e armazena pendências para envio posterior.
   - Pode integrar alertas por Telegram no futuro.

3. Relatório
   - Raspberry Pi recebe as mensagens via MQTT.
   - Armazena em SQLite e expõe um dashboard local.

## Estrutura do repositório

- [docs/arquitetura.md](docs/arquitetura.md) – arquitetura inicial e fluxo de comunicação.
- [firmware/sensor/src/main.cpp](firmware/sensor/src/main.cpp) – firmware base do sensor.
- [firmware/concentrator/src/main.cpp](firmware/concentrator/src/main.cpp) – firmware base do concentrador.
- [services/reporting/app.py](services/reporting/app.py) – serviço de ingestão MQTT + dashboard.
- [firmware/sensor/platformio.ini](firmware/sensor/platformio.ini) – configuração do PlatformIO para o sensor.
- [firmware/concentrator/platformio.ini](firmware/concentrator/platformio.ini) – configuração do PlatformIO para o concentrador.
- [services/reporting/requirements.txt](services/reporting/requirements.txt) – dependências do serviço em Python.

## Como começar

### 1. Firmware ESP32

- Instale o PlatformIO.
- Abra a pasta do firmware correspondente.
- Ajuste as credenciais Wi-Fi/MQTT e os parâmetros de caixa.
- Faça o upload para o ESP32.

### 2. Serviço de relatório na Raspberry Pi

```bash
cd services/reporting
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt
python3 app.py
```

A aplicação ficará disponível em http://<ip-da-raspberry>:8000/.

## Próximos passos recomendados

- Ajustar a fórmula do volume para o formato real da caixa.
- Definir os thresholds de status: cheia, normal, baixo e crítico.
- Implementar a fila persistente no concentrador para o caso de internet indisponível.
- Integrar o envio de alertas por Telegram.
- Validar a comunicação ESP-NOW com dois ESP32 físicos.
