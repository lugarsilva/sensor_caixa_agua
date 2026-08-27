# Troubleshooting - Problemas Comuns e Soluções

## 🎯 Visão Geral

Este documento é um guia completo de diagnóstico e solução de problemas do sistema de monitoramento de caixa d'água. Organizado por componente, cobre desde problemas de hardware até questões de software, com sintomas, causas e soluções detalhadas.

---

## 📋 Índice

1. [Problemas de Hardware](#problemas-de-hardware)
2. [Problemas de Comunicação NRF24L01+](#problemas-de-comunicação-nrf24l01)
3. [Problemas de Comunicação MQTT](#problemas-de-comunicação-mqtt)
4. [Problemas de Cálculos](#problemas-de-calculos)
5. [Problemas do Backend Python](#problemas-do-backend-python)
6. [Problemas do Grafana](#problemas-do-grafana)
7. [Problemas de Segurança](#problemas-de-seguranca)
8. [Ferramentas de Diagnóstico](#ferramentas-de-diagnostico)
9. [Comandos Úteis](#comandos-uteis)

---

## 🔧 Problemas de Hardware

### Problema 1.1: NRF24L01+ Não Inicializa

**Sintoma:**
```
[NRF24] ❌ ERRO! Hardware não encontrado.
```

**Causas Possíveis:**
1. Fiação incorreta (CE, CSN, SCK, MOSI, MISO)
2. Capacitor ausente entre VCC e GND
3. Alimentação 3.3V instável
4. Fios muito longos (>10cm)
5. Módulo NRF24 defeituoso

**Soluções:**

**Passo 1: Verificar fiação**
```
ESP32 GPIO 4  → NRF24 CE
ESP32 GPIO 5  → NRF24 CSN
ESP32 GPIO 18 → NRF24 SCK  (Hardware SPI)
ESP32 GPIO 23 → NRF24 MOSI (Hardware SPI)
ESP32 GPIO 19 → NRF24 MISO (Hardware SPI)
ESP32 3.3V    → NRF24 VCC
ESP32 GND     → NRF24 GND
```

**Passo 2: Adicionar capacitor**
- Capacitor eletrolítico 100µF 16V entre VCC e GND do NRF24
- OBRIGATÓRIO - sem ele, o módulo reinicia aleatoriamente
- Posicionar o mais próximo possível do módulo

**Passo 3: Verificar alimentação**
```bash
# Medir com multímetro
VCC do NRF24: deve ser 3.3V ± 0.1V
```

**Passo 4: Encurtar fios**
- Fios entre ESP32 e NRF24 devem ter no máximo 10cm
- Usar fios de boa qualidade (não jumper muito finos)

**Passo 5: Trocar módulo**
- Testar com outro NRF24L01+
- Módulos PA LNA são mais sensíveis a problemas de alimentação

---

### Problema 1.2: JSN-SR04M Retorna Leituras Inconsistentes

**Sintoma:**
```
[FILTRO] Leituras ordenadas: 25.3 48.2 48.3 48.5 120.0
```
(Valores variando muito, com outliers)

**Causas Possíveis:**
1. Divisor de tensão incorreto no ECHO
2. Sensor mal fixado (vibração)
3. Transdutor sujo ou com condensação
4. Objetos flutuantes na água
5. Interferência eletromagnética

**Soluções:**

**Passo 1: Verificar divisor de tensão**
```
JSN-SR04M ECHO (5V) ───[4.7kΩ]───┬─── GPIO 25 (3.3V)
                                  │
                              [9.4kΩ]
                                  │
                                 GND

# Medir no ponto após o divisor
# Deve ser ~3.3V quando o sensor envia pulso
# Se for 5V, o divisor está errado (risco de queimar ESP32!)
```

**Passo 2: Fixar melhor o sensor**
- Usar suporte rígido (não fita adesiva)
- Evitar vibração da bomba d'água
- Centralizar na tampa da caixa

**Passo 3: Limpar o transdutor**
- Desligar o sistema
- Limpar com pano seco e macio
- Não usar produtos químicos
- Verificar se há condensação

**Passo 4: Aumentar filtro de leituras**
```json
{
  "sensorId": 1,
  "numLeituras": 10
}
```

**Passo 5: Verificar zona cega**
- JSN-SR04M tem zona cega de ~25cm
- Sensor deve estar a pelo menos 30cm do nível máximo da água
- Se `alturaMinCm` for menor que 25cm, ajustar

---

### Problema 1.3: Bateria Mostra Valor Errado

**Sintoma:**
```
[SENSOR] Tensão da bateria: 5.20 V  (impossível para LiPo 3.7V)
```
ou
```
[SENSOR] Tensão da bateria: 1.50 V  (muito baixo)
```

**Causas Possíveis:**
1. Divisor de tensão incorreto
2. Fator de calibração errado
3. GPIO errado (GPIO 34 é somente entrada)
4. ADC do ESP32 não linear

**Soluções:**

**Passo 1: Verificar divisor de tensão**
```
Bateria (+) ───[10kΩ]───┬─── GPIO 34 (ADC)
                        │
                    [10kΩ]
                        │
Bateria (-) ───────────┴─── GND

# Medir no ponto médio
# Deve ser exatamente metade da tensão da bateria
# Ex: bateria 4.0V → ponto médio 2.0V
```

**Passo 2: Calibrar fator**
```cpp
// Medir tensão real com multímetro
// Ex: 4.05V

// Observar leitura do sensor
// Ex: 3.92V

// Calcular fator
// Fator = 4.05 / 3.92 = 1.033

// Ajustar no código
const float FATOR_DIVISOR_TENSAO = 2.0 * 1.033;  // 2.066
```

**Passo 3: Verificar GPIO**
- GPIO 34-39 são SOMENTE ENTRADA (não têm pull-up)
- Não usar GPIO 0, 2, 12, 15 (restrições no boot)

**Passo 4: Fazer média de múltiplas leituras**
```cpp
// Já implementado no código (10 amostras)
// Se ainda variar muito, aumentar para 20
```

---

### Problema 1.4: ESP32 Não Entra em Deep Sleep

**Sintoma:**
- Consumo alto em standby (>1mA em vez de ~10µA)
- Bateria dura muito menos do que o esperado

**Causas Possíveis:**
1. Periféricos não desligados antes do sleep
2. Pull-up/pull-down em GPIOs
3. Wi-Fi não desativado
4. NRF24 não desligado

**Soluções:**

**Passo 1: Desligar periféricos**
```cpp
void entrarDeepSleep(uint32_t segundos) {
  // Desliga o rádio
  radio.powerDown();
  
  // Desliga Wi-Fi (se estiver usando)
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  
  // Configura wakeup
  esp_sleep_enable_timer_wakeup(segundos * 1000000ULL);
  
  // Entra em deep sleep
  esp_deep_sleep_start();
}
```

**Passo 2: Verificar GPIOs**
- GPIOs com pull-up externo consomem energia
- Configurar GPIOs não usados como INPUT ou OUTPUT LOW

**Passo 3: Medir consumo**
```bash
# Usar multímetro em modo µA
# Deep sleep deve mostrar ~10µA
# Se mostrar >100µA, há problema
```

---

### Problema 1.5: Raspberry Pi Superaquece

**Sintoma:**
```bash
vcgencmd measure_temp
temp=75.0'C  # Acima de 70°C é preocupante
```

**Causas Possíveis:**
1. Case sem ventilação
2. Dissipador ausente ou mal instalado
3. Ambiente muito quente
4. Carga excessiva na CPU

**Soluções:**

**Passo 1: Verificar temperatura**
```bash
# Monitorar em tempo real
watch -n 1 vcgencmd measure_temp

# Deve ficar entre 40-60°C em operação normal
```

**Passo 2: Instalar dissipador**
- Dissipador de alumínio no chip principal
- Pasta térmica entre chip e dissipador
- Case com ventilação adequada

**Passo 3: Reduzir carga**
- Desativar serviços desnecessários
- Verificar processos pesados: `top`
- Considerar throttling da CPU

**Passo 4: Melhorar ventilação**
- Não colocar o Pi em local fechado
- Usar case com furos de ventilação
- Considerar ventoinha pequena (5V)

---

## 📡 Problemas de Comunicação NRF24L01+

### Problema 2.1: Sensor Envia Mas Concentrador Não Recebe

**Sintoma:**
- Serial do sensor mostra: `[DADOS] ✅ Enviado com sucesso`
- Serial do concentrador não mostra: `[NRF24] 📨 Mensagem recebida`

**Causas Possíveis:**
1. Endereços diferentes entre sensor e concentrador
2. Canais diferentes
3. Distância muito grande
4. Interferência 2.4GHz
5. Potência muito baixa

**Soluções:**

**Passo 1: Verificar endereços**
```cpp
// No SENSOR:
const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";
const uint8_t ENDERECO_ESTE_SENSOR[] = "SNS01";

// No CONCENTRADOR:
const uint8_t ENDERECO_CONCENTRADOR[] = "RCVR1";
const uint8_t ENDERECOS_SENSORES[][6] = { "SNS01", "SNS02", "SNS03" };

// ⚠️ Endereços devem ser EXATAMENTE iguais (5 bytes, case-sensitive)
```

**Passo 2: Verificar canal**
```cpp
// Ambos devem usar o mesmo canal
const uint8_t NRF24_CHANNEL = 76;  // Deve ser igual em todos
```

**Passo 3: Aproximar dispositivos**
- Testar com sensor e concentrador a 1 metro de distância
- Se funcionar, o problema é alcance
- Aumentar potência: `radio.setPALevel(RF24_PA_MAX)`

**Passo 4: Verificar interferência**
- Canal 76 evita canais típicos de Wi-Fi (1, 6, 11)
- Afastar de roteadores Wi-Fi, microondas, telefones sem fio
- Usar antena externa do PA LNA

**Passo 5: Diminuir velocidade**
```cpp
radio.setDataRate(RF24_250KBPS);  // Mais alcance, menos velocidade
```

---

### Problema 2.2: Sensor Não Recebe Configuração do Concentrador

**Sintoma:**
```
[CONFIG] ⚠️ Timeout. Usando config local.
```

**Causas Possíveis:**
1. Concentrador não está escutando
2. Endereço do sensor errado
3. Concentrador não tem perfil para este sensorId
4. Timeout muito curto

**Soluções:**

**Passo 1: Verificar se concentrador está rodando**
```bash
# No Serial do concentrador
# Deve aparecer: [NRF24] ✅ Inicializado e escutando.
```

**Passo 2: Verificar perfil no concentrador**
```json
// Enviar via MQTT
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

Verificar nos logs do concentrador:
```
[NVS] ✅ Perfil salvo com sucesso no NVS!
```

**Passo 3: Aumentar timeout**
```cpp
const unsigned long CONFIG_TIMEOUT_MS = 2000;  // Era 1000
```

**Passo 4: Verificar endereço de resposta**
```cpp
// No CONCENTRADOR, ao responder:
radio.openWritingPipe(ENDERECOS_SENSORES[sensorId - 1]);
// sensorId=1 → ENDERECOS_SENSORES[0] → "SNS01" ✓
```

---

### Problema 2.3: Comunicação Intermitente

**Sintoma:**
- Algumas mensagens chegam, outras não
- Funciona de manhã, não funciona à tarde

**Causas Possíveis:**
1. Interferência variável (Wi-Fi, microondas)
2. Bateria fraca do sensor
3. Capacitor do NRF24 defeituoso
4. Antena do PA LNA mal conectada

**Soluções:**

**Passo 1: Verificar bateria**
```
[SENSOR] Tensão da bateria: 3.20 V  # Abaixo de 3.3V é problemático
```
- Trocar/recarregar bateria
- Verificar divisor de tensão

**Passo 2: Verificar capacitor**
- Capacitor 100µF deve estar em bom estado
- Testar com outro capacitor
- Posicionar próximo ao módulo

**Passo 3: Verificar antena**
- Antena do PA LNA deve estar bem rosqueada
- Não pode tocar em metal
- Orientar para o concentrador

**Passo 4: Mudar canal**
```cpp
const uint8_t NRF24_CHANNEL = 100;  // Testar outro canal
// ⚠️ Deve mudar em TODOS os dispositivos
```

---

## 🌐 Problemas de Comunicação MQTT

### Problema 3.1: MQTT rc=5 (Not Authorized)

**Sintoma:**
```
[MQTT] FALHA! rc=5
```
ou
```
❌ Falha na conexão MQTT. Código: 5
```

**Causa:**
Credenciais (usuário/senha) incorretas

**Solução:**

**Passo 1: Verificar credenciais no concentrador**
```cpp
// secrets.h
const char* MQTT_USER     = "seu_usuario_correto";
const char* MQTT_PASSWORD = "sua_senha_correta";
```

**Passo 2: Verificar credenciais no Raspberry Pi**
```python
# mqtt_listener.py
MQTT_USER = "seu_usuario_correto"
MQTT_PASSWORD = "sua_senha_correta"
```

**Passo 3: Confirmar no broker**
- Acessar painel do HiveMQ Cloud
- Verificar se o usuário existe
- Resetar senha se necessário

**Passo 4: Testar com MQTT Explorer**
- Baixar MQTT Explorer (https://mqtt-explorer.com/)
- Tentar conectar com as mesmas credenciais
- Se funcionar no MQTT Explorer, o problema está no código

---

### Problema 3.2: Concentrador Publica Mas Raspberry Não Recebe

**Sintoma:**
- Serial do concentrador mostra: `[MQTT] ✅ Publicada em casa/caixa_agua/leitura/1`
- Script Python não mostra log de recebimento

**Causas Possíveis:**
1. Script Python não está rodando
2. Tópico de assinatura errado
3. Credenciais diferentes
4. Firewall bloqueando

**Soluções:**

**Passo 1: Verificar se script está rodando**
```bash
systemctl status mqtt_listener.service

# Deve mostrar: active (running)
```

**Passo 2: Verificar logs do script**
```bash
journalctl -u mqtt_listener.service -f

# Deve mostrar mensagens de recebimento
```

**Passo 3: Verificar tópico de assinatura**
```python
# mqtt_listener.py
MQTT_TOPIC = "casa/caixa_agua/leitura/+"  # ← O "+" é crucial!
```

**Passo 4: Testar com MQTT Explorer**
- Assinar o tópico `casa/caixa_agua/leitura/+`
- Verificar se as mensagens chegam
- Se chegarem no MQTT Explorer mas não no Python, problema está no script

---

### Problema 3.3: Fila Offline Não Processa

**Sintoma:**
```
[LITTLEFS] Processando fila offline...
[LITTLEFS] 0 leituras enviadas da fila
```
(Mas há mensagens na fila)

**Causas Possíveis:**
1. MQTT não está conectado
2. Wi-Fi não está conectado
3. Arquivo de fila corrompido
4. Espaço insuficiente no LittleFS

**Soluções:**

**Passo 1: Verificar conectividade**
```
[WIFI] IP: 192.168.1.50  # Deve aparecer
[MQTT] ✅ Conectado ao broker  # Deve aparecer
```

**Passo 2: Verificar conteúdo da fila**
```cpp
// Adicionar debug no código
File file = LittleFS.open("/queue.jsonl", "r");
while (file.available()) {
  String line = file.readStringUntil('\n');
  Serial.printf("[DEBUG] Fila: %s\n", line.c_str());
}
file.close();
```

**Passo 3: Limpar fila manualmente**
```cpp
LittleFS.remove("/queue.jsonl");
```

**Passo 4: Verificar espaço no LittleFS**
```cpp
Serial.printf("LittleFS: %u / %u bytes\n", 
              LittleFS.usedBytes(), LittleFS.totalBytes());
```

---

## 🧮 Problemas de Cálculos

### Problema 4.1: Volume Negativo

**Sintoma:**
```json
{
  "volume_litros": -408.6764,
  "percentual": 0,
  "status": "critico"
}
```

**Causa:**
`alturaMaxCm` configurado com valor errado (ex: 0.97 em vez de 97.0)

**Solução:**

**Passo 1: Verificar configuração**
```json
// ❌ ERRADO (valor em metros)
{
  "alturaMaxCm": 0.97
}

// ✅ CORRETO (valor em centímetros)
{
  "alturaMaxCm": 97.0
}
```

**Passo 2: Enviar configuração correta via MQTT**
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

**Passo 3: Verificar nos logs do concentrador**
```
[MQTT] Novo perfil recebido:
----------------------------------------
  PERFIL DO SENSOR 1
----------------------------------------
  Altura Máx (vazia):   97.0 cm  ← Deve ser 97.0, não 0.97
  Altura Mín (cheia):   31.0 cm
----------------------------------------
[NVS] ✅ Perfil salvo com sucesso no NVS!
```

---

### Problema 4.2: Volume Muito Alto (ex: 1800L em caixa de 1000L)

**Sintoma:**
```json
{
  "volume_litros": 1866.338,
  "percentual": 74.4
}
```
(Caixa de 1000L mostrando 1866L)

**Causa:**
Configuração antiga ainda no NVS (valores padrão do código)

**Solução:**

**Passo 1: Enviar configuração via MQTT**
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

**Passo 2: Verificar se foi salvo**
```
[NVS] ✅ Perfil encontrado no NVS para sensor 1
```

**Passo 3: Se não foi salvo, limpar NVS**
```cpp
// Adicionar temporariamente no setup()
prefs.begin("caixas", false);
prefs.clear();
prefs.end();
Serial.println("[NVS] NVS limpo!");
```

**Passo 4: Reiniciar o concentrador**
- Pressionar botão RESET
- Ou desligar e ligar

---

### Problema 4.3: Percentual Sempre 0%

**Sintoma:**
```json
{
  "percentual": 0,
  "status": "critico"
}
```
(Mesmo com água na caixa)

**Causa:**
`alturaUtil` é zero ou negativo (`alturaMaxCm <= alturaMinCm`)

**Solução:**

**Passo 1: Verificar configuração**
```json
// ❌ ERRADO (alturaMaxCm < alturaMinCm)
{
  "alturaMaxCm": 30.0,
  "alturaMinCm": 97.0
}

// ✅ CORRETO (alturaMaxCm > alturaMinCm)
{
  "alturaMaxCm": 97.0,
  "alturaMinCm": 31.0
}
```

**Passo 2: Entender as alturas**
```
alturaMaxCm = distância do sensor ao fundo (caixa VAZIA)
alturaMinCm = distância do sensor à água (caixa CHEIA)

alturaMaxCm DEVE ser maior que alturaMinCm
```

**Passo 3: Medir corretamente**
```bash
# Com a caixa VAZIA
# Medir do sensor até o fundo
# Ex: 97 cm → alturaMaxCm = 97.0

# Com a caixa CHEIA
# Medir do sensor até a água
# Ex: 31 cm → alturaMinCm = 31.0
```

---

### Problema 4.4: Volume Constante com Leituras Diferentes

**Sintoma:**
```json
// Leitura 1
{"distancia_cm": 85.78, "volume_litros": -408.67}

// Leitura 2
{"distancia_cm": 48.16, "volume_litros": -408.67}
```
(Leituras diferentes, mesmo volume)

**Causa:**
Configuração não foi atualizada no NVS (usando valores padrão antigos)

**Solução:**

**Passo 1: Verificar logs do concentrador**
```
[NRF24] Perfil carregado para cálculo:
----------------------------------------
  PERFIL DO SENSOR 1
----------------------------------------
  Altura Máx (vazia):   0.97 cm  ← ⚠️ Valor errado!
----------------------------------------
```

**Passo 2: Enviar configuração correta**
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

**Passo 3: Verificar se foi aplicado**
```
[NRF24] Perfil carregado para cálculo:
----------------------------------------
  PERFIL DO SENSOR 1
----------------------------------------
  Altura Máx (vazia):   97.0 cm  ← ✅ Agora está correto!
----------------------------------------
```

**Passo 4: Forçar nova leitura**
- Pressionar RESET no sensor
- Ou aguardar o próximo ciclo de sleep

---

## 🐍 Problemas do Backend Python

### Problema 5.1: ModuleNotFoundError: No module named 'paho'

**Sintoma:**
```
ModuleNotFoundError: No module named 'paho'
```

**Causa:**
Biblioteca `paho-mqtt` não instalada

**Solução:**

**Opção 1: Via apt (Recomendado)**
```bash
apt install python3-paho-mqtt -y
```

**Opção 2: Via pip (Alternativa)**
```bash
pip3 install paho-mqtt --break-system-packages
```

**Verificar instalação:**
```bash
python3 -c "import paho.mqtt.client as mqtt; print('OK')"
```

---

### Problema 5.2: Externally Managed Environment

**Sintoma:**
```
error: externally-managed-environment

× This environment is externally managed
```

**Causa:**
DietPi/Debian Bookworm bloqueia instalação via pip para proteger o sistema

**Solução:**

**Opção 1: Usar apt (Recomendado)**
```bash
apt install python3-paho-mqtt python3-requests -y
```

**Opção 2: Forçar com pip (Não recomendado)**
```bash
pip3 install paho-mqtt requests --break-system-packages
```

**Opção 3: Usar ambiente virtual**
```bash
python3 -m venv /opt/caixa_agua/venv
source /opt/caixa_agua/venv/bin/activate
pip install paho-mqtt requests
```

---

### Problema 5.3: Serviço Não Inicia no Boot

**Sintoma:**
```bash
systemctl status mqtt_listener.service
# Mostra: inactive (dead)
```

**Causas Possíveis:**
1. Serviço não habilitado
2. Erro no script
3. Permissões incorretas
4. Dependência não satisfeita

**Soluções:**

**Passo 1: Habilitar serviço**
```bash
systemctl enable mqtt_listener.service
```

**Passo 2: Verificar logs**
```bash
journalctl -u mqtt_listener.service -n 50 --no-pager
```

**Passo 3: Verificar permissões**
```bash
chmod +x /opt/caixa_agua/mqtt_listener.py
ls -la /opt/caixa_agua/mqtt_listener.py
```

**Passo 4: Testar manualmente**
```bash
python3 -u /opt/caixa_agua/mqtt_listener.py
```

**Passo 5: Verificar arquivo de serviço**
```bash
cat /etc/systemd/system/mqtt_listener.service

# Deve ter:
# ExecStart=/usr/bin/python3 -u /opt/caixa_agua/mqtt_listener.py
# After=network-online.target
```

---

### Problema 5.4: Banco de Dados Corrompido

**Sintoma:**
```
sqlite3.OperationalError: database disk image is malformed
```

**Causa:**
Desligamento incorreto do Raspberry Pi (queda de energia, remover cartão SD)

**Solução:**

**Passo 1: Parar o serviço**
```bash
systemctl stop mqtt_listener.service
```

**Passo 2: Verificar integridade**
```bash
sqlite3 /opt/caixa_agua/caixa_agua.db "PRAGMA integrity_check;"
```

**Passo 3: Se corrompido, restaurar do backup**
```bash
# Listar backups disponíveis
ls -lh /opt/caixa_agua/backups/

# Restaurar o mais recente
gunzip -c /opt/caixa_agua/backups/caixa_agua_20260717_030000.db.gz > /opt/caixa_agua/caixa_agua.db

# Ajustar permissões
chmod 666 /opt/caixa_agua/caixa_agua.db
```

**Passo 4: Se não houver backup, recriar banco**
```bash
# Renomear banco corrompido
mv /opt/caixa_agua/caixa_agua.db /opt/caixa_agua/caixa_agua.db.corrompido

# Reiniciar serviço (vai criar banco novo)
systemctl start mqtt_listener.service
```

**Passo 5: Prevenir no futuro**
- Configurar backup automático (ver `08_Backend_Code.md`)
- Usar fonte de alimentação estável
- Não remover cartão SD com o Pi ligado

---

## 📊 Problemas do Grafana

### Problema 6.1: Coluna "time" Vazia no Gráfico

**Sintoma:**
- Gráfico não aparece
- Coluna time em branco na tabela

**Causa:**
`time` é uma função reservada do SQLite, e o plugin pode não reconhecer

**Solução 1: Usar aspas duplas**

```sql
SELECT 
  recebido_em AS "time",  -- ← Aspas duplas são OBRIGATÓRIAS
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

**Solução 2: Usar outro nome**

```sql
SELECT 
  recebido_em AS timestamp,  -- ← Nome diferente, sem aspas
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

Depois configurar em **Query options → Time column**: `timestamp`

**Solução 3: Usar timestamp Unix**

```sql
SELECT 
  timestamp AS "time",  ← timestamp Unix em segundos
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp ASC
```

---

### Problema 6.2: Data com Ano Errado (1806)

**Sintoma:**
```
1806-06-18 12:37:42 | 715
```
(Data aparece no ano 1806 em vez de 2026)

**Causa:**
Grafana interpretando timestamp Unix como microssegundos em vez de segundos

**Solução:**
NÃO multiplicar por 1000

```sql
-- ❌ ERRADO (causa overflow)
SELECT (timestamp * 1000) AS "time"

-- ✅ CORRETO (timestamp já está em segundos)
SELECT timestamp AS "time"
```

**Alternativa: Usar recebido_em**

```sql
SELECT 
  recebido_em AS "time",  ← Já está em formato datetime
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

---

### Problema 6.3: Grafana Não Abre no Navegador

**Sintoma:**
- Serviço está rodando (`active (running)`)
- Mas não acessa pelo navegador

**Diagnóstico 1: Verificar porta**

```bash
ss -tlnp | grep grafana
```

Se aparecer `127.0.0.1:3001`, está escutando apenas no localhost.

**Solução:**

```bash
nano /etc/grafana/grafana.ini
```

Alterar:
```ini
[server]
http_addr = 0.0.0.0  # ← Escuta em todas as interfaces
http_port = 3001      # ← Use a porta que apareceu no ss
```

Reiniciar:
```bash
systemctl restart grafana-server
```

**Diagnóstico 2: Firewall bloqueando**

```bash
# Verificar regras
iptables -L -n | grep 3001

# Liberar porta
iptables -I INPUT -p tcp --dport 3001 -j ACCEPT

# Salvar regras
apt install iptables-persistent -y
netfilter-persistent save
```

**Diagnóstico 3: Plugin SQLite não instalado**

```bash
grafana-cli --homepath /usr/share/grafana plugins ls

# Se não aparecer frser-sqlite-datasource, instalar:
grafana-cli --homepath /usr/share/grafana plugins install frser-sqlite-datasource
systemctl restart grafana-server
```

---

### Problema 6.4: Senha Admin Não Funciona

**Sintoma:**
Login com `admin/admin` não funciona

**Solução 1: Reset com grafana-cli**

```bash
grafana-cli --homepath /usr/share/grafana admin reset-admin-password NovaSenhaForte123!

systemctl restart grafana-server
```

**Nota:** O parâmetro `--homepath /usr/share/grafana` é necessário no DietPi.

**Solução 2: Reset direto no SQLite**

```bash
# Instalar utilitário
apt install apache2-utils -y

# Gerar hash da senha
HASH=$(htpasswd -nbBC 10 "" "NovaSenhaForte123!" | tr -d ':\n' | cut -c 2-)

# Aplicar no banco
sqlite3 /var/lib/grafana/grafana.db "UPDATE user SET password = '$HASH' WHERE login = 'admin';"

# Reiniciar
systemctl restart grafana-server
```

---

### Problema 6.5: Gráfico Não Aparece Mesmo com Dados

**Sintoma:**
- Query retorna dados (testar com botão "Run queries")
- Mas gráfico fica vazio

**Solução 1: Verificar Visualization**

No painel direito, topo:
- Deve estar: `Time series`
- NÃO pode ser: `Table`, `Stat`, `Gauge`

**Solução 2: Verificar Format**

Em **Query options** (logo abaixo da query SQL):
- Format: `Time series` ⚠️ CRUCIAL!
- NÃO pode ser: `Table`

**Solução 3: Verificar Time Range**

No canto superior direito:
- Se estiver em `Last 6 hours` e os dados forem antigos, não vai aparecer
- Mudar para `Last 24 hours`, `Last 7 days` ou `All`

**Solução 4: Forçar tipo da coluna**

1. Vá em **Transform** (aba ao lado de "Query")
2. Clique em **Add transformation**
3. Escolha **Convert field type**
4. Field: `time` (ou o nome que você usou)
5. Type: `Time`
6. Clique em **Apply**

---

### Problema 6.6: Erro de Permissão no Banco

**Sintoma:**
Ao testar o data source, aparece erro de permissão

**Solução:**

```bash
# Dá permissão para o usuário do Grafana
chmod 666 /opt/caixa_agua/caixa_agua.db
chmod 755 /opt/caixa_agua

# Verifica proprietário
ls -la /opt/caixa_agua/caixa_agua.db

# Se necessário, muda para o usuário do Grafana
chown grafana:grafana /opt/caixa_agua/caixa_agua.db
```

---

## 🔐 Problemas de Segurança

### Problema 7.1: Credenciais Expostas no GitHub

**Sintoma:**
Arquivo `secrets.h` foi commitado acidentalmente

**Solução Imediata:**

**Passo 1: TROCAR TODAS AS CREDENCIAIS**
- Senha do Wi-Fi
- Senha do MQTT
- Token do Telegram (via @BotFather → `/revoke`)
- API Key do OneSignal
- Senha do Grafana

**Passo 2: Limpar histórico do Git**

```bash
# Usando BFG Repo-Cleaner (recomendado)
# Baixar em: https://rtyley.github.io/bfg-repo-cleaner/
java -jar bfg.jar --delete-files secrets.h meu-repositorio.git

cd meu-repositorio.git
git reflog expire --expire=now --all
git gc --prune=now
git push --force
```

**Passo 3: Contatar o GitHub**
- Abrir ticket em https://support.github.com/
- Solicitar remoção de caches

**Passo 4: Monitorar**
- Verificar atividades suspeitas nas próximas semanas
- Monitorar logs do broker MQTT

---

### Problema 7.2: Acesso Não Autorizado ao Grafana

**Sintoma:**
Logs mostram tentativas de login suspeitas

**Solução:**

**Passo 1: Trocar senha imediatamente**
```bash
grafana-cli --homepath /usr/share/grafana admin reset-admin-password NovaSenhaMuitoForte123!
systemctl restart grafana-server
```

**Passo 2: Verificar logs**
```bash
journalctl -u grafana-server --since "24 hours ago" | grep -i "login\|auth"
```

**Passo 3: Ativar 2FA**
1. Login como admin
2. Ir em **Profile** → **Security**
3. Ativar **Two-factor authentication**
4. Escanear QR code com app autenticador

**Passo 4: Revisar usuários**
```bash
sqlite3 /var/lib/grafana/grafana.db "SELECT id, login, email FROM user;"
```

**Passo 5: Considerar Cloudflare Tunnel**
- Mais seguro que port forwarding
- Não expõe porta diretamente na internet

---

## 🔍 Ferramentas de Diagnóstico

### Ferramenta 1: MQTT Explorer

**Download:** https://mqtt-explorer.com/

**Uso:**
1. Instalar e abrir
2. Configurar conexão:
   - Host: `seu-cluster.hivemq.com`
   - Port: `8883`
   - Username: seu usuário
   - Password: sua senha
   - Advanced → TLS: ON
3. Conectar
4. Assinar tópico: `casa/#`
5. Observar todas as mensagens

**Vantagens:**
- Visualiza todas as mensagens em tempo real
- Permite publicar mensagens de teste
- Mostra histórico de mensagens retained

---

### Ferramenta 2: Serial Monitor do Arduino IDE

**Configuração:**
- Baud rate: `115200`
- Line ending: `Newline`

**Uso:**
- Conectar ESP32 via USB
- Abrir Serial Monitor
- Observar logs em tempo real

**Dica:**
- Usar `Serial.printf()` para logs formatados
- Adicionar timestamps nos logs

---

### Ferramenta 3: journalctl (Raspberry Pi)

**Comandos úteis:**

```bash
# Logs em tempo real
journalctl -f

# Logs de um serviço específico
journalctl -u mqtt_listener.service -f

# Últimas 50 linhas
journalctl -u mqtt_listener.service -n 50 --no-pager

# Logs das últimas 24 horas
journalctl -u mqtt_listener.service --since "24 hours ago"

# Logs desde o último boot
journalctl -u mqtt_listener.service --boot

# Filtrar por palavra-chave
journalctl -u mqtt_listener.service | grep -i "erro"
```

---

### Ferramenta 4: SQLite3 (Raspberry Pi)

**Acesso ao banco:**
```bash
sqlite3 /opt/caixa_agua/caixa_agua.db
```

**Comandos úteis:**
```sql
-- Ver tabelas
.tables

-- Ver estrutura
.schema leituras

-- Contar registros
SELECT COUNT(*) FROM leituras;

-- Últimas 10 leituras
SELECT datetime(timestamp, 'unixepoch', 'localtime'), 
       sensor_id, volume_litros, status 
FROM leituras 
ORDER BY timestamp DESC 
LIMIT 10;

-- Sair
.quit
```

---

### Ferramenta 5: nmap (Scanner de Rede)

**Instalação:**
```bash
apt install nmap -y
```

**Uso:**
```bash
# Escanear portas do Raspberry
nmap -p 22,3001,8883 <IP_DO_RASPBERRY>

# Escanear rede local
nmap -sn 192.168.1.0/24
```

---

## 📋 Comandos Úteis

### ESP32 (Arduino IDE)

```bash
# Limpar cache de compilação
Sketch → Limpar Cache de Compilação

# Verificar uso de memória
Sketch → Compilar (mostra no final)

# Upload via USB
Sketch → Upload (Ctrl+U)

# Monitor Serial
Ferramentas → Monitor Serial (Ctrl+Shift+M)
```

### Raspberry Pi (SSH)

```bash
# Status de todos os serviços do projeto
systemctl status mqtt_listener.service boot_notifier.service grafana-server

# Reiniciar todos os serviços
systemctl restart mqtt_listener.service boot_notifier.service grafana-server

# Ver uso de disco
df -h

# Ver uso de memória
free -h

# Ver processos rodando
ps aux | grep python

# Ver portas abertas
ss -tlnp

# Ver temperatura do CPU
vcgencmd measure_temp

# Atualizar sistema
apt update && apt upgrade -y

# Reiniciar
reboot

# Desligar
shutdown -h now
```

### Backup e Restauração

```bash
# Backup manual do banco
sqlite3 /opt/caixa_agua/caixa_agua.db ".backup /tmp/backup.db"

# Compactar banco
sqlite3 /opt/caixa_agua/caixa_agua.db "VACUUM;"

# Restaurar do backup
gunzip -c /opt/caixa_agua/backups/caixa_agua_ULTIMO.db.gz > /opt/caixa_agua/caixa_agua.db

# Backup dos serviços
tar -czf ~/servicos_backup.tar.gz /etc/systemd/system/*.service

# Backup completo do projeto
tar -czf ~/caixa_agua_backup.tar.gz /opt/caixa_agua/
```

### Limpeza

```bash
# Limpar logs antigos
journalctl --vacuum-time=7d

# Limpar backups antigos
find /opt/caixa_agua/backups -name "*.gz" -mtime +30 -delete

# Limpar cache do apt
apt clean

# Limpar arquivos temporários
rm -rf /tmp/*
```

---

## 📞 Suporte e Recursos

### Documentação do Projeto

- `01_Arquitetura.md` - Visão geral do sistema
- `02_Hardware.md` - Hardwares e pinagem
- `03_Protocolos.md` - Protocolos de comunicação
- `04_Calculos.md` - Fórmulas geométricas
- `05_Seguranca.md` - Boas práticas de segurança
- `06_Sensor_Code.md` - Código fonte do sensor
- `07_Concentrador_Code.md` - Código do concentrador
- `08_Backend_Code.md` - Scripts Python
- `09_Grafana.md` - Configuração do dashboard

### Recursos Externos

**ESP32:**
- Documentação oficial: https://docs.espressif.com/projects/esp-idf/
- Biblioteca RF24: https://github.com/nRF24/RF24
- Biblioteca PubSubClient: https://github.com/knolleary/pubsubclient

**Raspberry Pi:**
- Documentação oficial: https://www.raspberrypi.org/documentation/
- DietPi: https://dietpi.com/

**Grafana:**
- Documentação oficial: https://grafana.com/docs/
- Plugin SQLite: https://github.com/frser/grafana-sqlite-datasource

**MQTT:**
- HiveMQ Cloud: https://www.hivemq.com/cloud/
- MQTT Explorer: https://mqtt-explorer.com/

### Comunidades

- Fórum ESP32: https://www.esp32.com/
- Fórum Raspberry Pi: https://www.raspberrypi.org/forums/
- Comunidade Grafana: https://community.grafana.com/
- Stack Overflow (tag: esp32, mqtt, grafana)

---

## ✅ Checklist de Troubleshooting

Quando encontrar um problema, siga este checklist:

### 1. Identificar o Componente
- [ ] É problema de hardware? (ESP32, NRF24, sensor, Raspberry)
- [ ] É problema de comunicação? (NRF24, MQTT, Wi-Fi)
- [ ] É problema de cálculo? (volume, percentual, status)
- [ ] É problema de software? (Python, Grafana, serviços)
- [ ] É problema de segurança? (credenciais, acesso)

### 2. Coletar Informações
- [ ] Verificar logs (Serial, journalctl, arquivos)
- [ ] Verificar configurações (secrets.h, NVS, MQTT)
- [ ] Verificar conectividade (Wi-Fi, MQTT, rede)
- [ ] Verificar permissões (arquivos, serviços)

### 3. Isolar o Problema
- [ ] Testar componente por componente
- [ ] Usar ferramentas de diagnóstico (MQTT Explorer, Serial Monitor)
- [ ] Comparar com funcionamento esperado
- [ ] Verificar se há mudanças recentes

### 4. Aplicar Solução
- [ ] Consultar este documento
- [ ] Aplicar solução recomendada
- [ ] Testar se funcionou
- [ ] Documentar o que foi feito

### 5. Prevenir Recorrência
- [ ] Identificar causa raiz
- [ ] Implementar melhoria (código, hardware, configuração)
- [ ] Atualizar documentação
- [ ] Compartilhar aprendizado

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard