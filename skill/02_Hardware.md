# Hardware do Sistema de Monitoramento de Caixa D'Água

## 🎯 Visão Geral

Este documento detalha todos os componentes de hardware utilizados no projeto, incluindo pinagem, esquemas de ligação, divisores de tensão, alimentação e montagem. O sistema é composto por dois tipos de placas ESP32 (sensor e concentrador) e um backend em Raspberry Pi.

---

## 📋 Lista de Componentes

### Sensor ESP32 (por unidade)

| Item | Quantidade | Função |
|---|---|---|
| ESP32 DevKit V1 (38 pinos) | 1 | Microcontrolador principal |
| JSN-SR04M | 1 | Sensor ultrassônico impermeável |
| NRF24L01+ PA LNA (com antena) | 1 | Módulo RF de longo alcance |
| Capacitor eletrolítico 100µF 16V | 1 | Estabilização NRF24 |
| Resistor 4.7kΩ | 1 | Divisor de tensão ECHO |
| Resistor 9.4kΩ (ou 10kΩ) | 1 | Divisor de tensão ECHO |
| Resistor 10kΩ | 2 | Divisor de tensão bateria |
| Caixa plástica IP65 | 1 | Proteção contra umidade |
| Fios e conectores | - | Interligação |

### Concentrador ESP32

| Item | Quantidade | Função |
|---|---|---|
| ESP32 DevKit V1 (38 pinos) | 1 | Microcontrolador principal |
| NRF24L01+ PA LNA (com antena) | 1 | Módulo RF de longo alcance |
| Capacitor eletrolítico 100µF 16V | 1 | Estabilização NRF24 |
| Cabo USB + fonte 5V 2A | 1 | Alimentação contínua |
| Caixa plástica | 1 | Proteção |

### Backend

| Item | Quantidade | Função |
|---|---|---|
| Raspberry Pi 3B+ (ou 4B) | 1 | Servidor local |
| Cartão SD 32GB Classe 10 | 1 | Armazenamento |
| Fonte oficial 5V 2.5A | 1 | Alimentação estável |
| Case com dissipador | 1 | Proteção térmica |

---

## 🔌 Pinagem Detalhada - Sensor ESP32

### NRF24L01+ (Hardware SPI)

```
┌─────────────────────────────────────────────────────────┐
│              ESP32 38 Pinos (Sensor)                    │
│                                                         │
│  GPIO 4  ──────────────────────── CE   (NRF24)         │
│  GPIO 5  ──────────────────────── CSN  (NRF24)         │
│  GPIO 18 ──────────────────────── SCK  (Hardware SPI)  │
│  GPIO 23 ──────────────────────── MOSI (Hardware SPI)  │
│  GPIO 19 ──────────────────────── MISO (Hardware SPI)  │
│  3.3V    ──────────────────────── VCC  (NRF24)         │
│  GND     ──────────────────────── GND  (NRF24)         │
│                                                         │
│  [Capacitor 100µF entre VCC e GND do NRF24]            │
└─────────────────────────────────────────────────────────┘
```

**Tabela de Conexões:**

| ESP32 | NRF24L01+ | Função |
|---|---|---|
| GPIO 4 | CE | Chip Enable (ativa transmissão) |
| GPIO 5 | CSN | Chip Select (seleção SPI) |
| GPIO 18 | SCK | Clock SPI (hardware) |
| GPIO 23 | MOSI | Master Out Slave In |
| GPIO 19 | MISO | Master In Slave Out |
| 3.3V | VCC | Alimentação |
| GND | GND | Terra |

**Observações importantes:**
- Usar **Hardware SPI** (mais rápido e confiável que Software SPI)
- Capacitor 100µF **obrigatório** entre VCC e GND do NRF24
- Fios curtos (< 10cm) entre ESP32 e NRF24
- Alimentação 3.3V estável (USB de qualidade ou regulador dedicado)

---

### JSN-SR04M (Sensor Ultrassônico)

```
┌─────────────────────────────────────────────────────────┐
│              ESP32 38 Pinos (Sensor)                    │
│                                                         │
│  GPIO 26 ──────────────────────── TRIG (JSN-SR04M)     │
│                                                         │
│  GPIO 25 ────┬────────────────── ECHO (via divisor)    │
│              │                                          │
│          [4.7kΩ]                                        │
│              │                                          │
│          [9.4kΩ]                                        │
│              │                                          │
│             GND                                         │
│                                                         │
│  5V        ──────────────────────── VCC  (JSN-SR04M)   │
│  GND       ──────────────────────── GND  (JSN-SR04M)   │
└─────────────────────────────────────────────────────────┘
```

**Tabela de Conexões:**

| ESP32 | JSN-SR04M | Função |
|---|---|---|
| GPIO 26 | TRIG | Trigger (pulso de 10µs) |
| GPIO 25 | ECHO | Echo (via divisor de tensão) |
| 5V | VCC | Alimentação |
| GND | GND | Terra |

**Divisor de Tensão para ECHO:**

```
JSN-SR04M ECHO (5V) ───[4.7kΩ]───┬─── GPIO 25 (3.3V)
                                  │
                              [9.4kΩ]
                                  │
                                 GND
```

**Cálculo do divisor:**
```
Vout = Vin × (R2 / (R1 + R2))
Vout = 5V × (9.4kΩ / (4.7kΩ + 9.4kΩ))
Vout = 5V × (9.4 / 14.1)
Vout = 5V × 0.667
Vout ≈ 3.33V ✓ (seguro para ESP32)
```

**Por que o divisor é necessário?**
- JSN-SR04M opera em 5V e envia sinal de 5V no ECHO
- ESP32 GPIO opera em 3.3V (máximo tolerado)
- Sem divisor, o ESP32 pode ser danificado permanentemente
- O divisor reduz 5V para ~3.3V de forma segura

**Alternativa com resistores mais comuns:**
```
R1 = 4.7kΩ, R2 = 10kΩ (valores comerciais)
Vout = 5V × (10 / (4.7 + 10)) = 3.40V ✓ (ainda seguro)
```

---

### Bateria (ADC para Medição de Tensão)

```
┌─────────────────────────────────────────────────────────┐
│              ESP32 38 Pinos (Sensor)                    │
│                                                         │
│  GPIO 34 ────┬────────────────── Ponto médio divisor   │
│              │                                          │
│          [10kΩ]                                         │
│              │                                          │
│          [10kΩ]                                         │
│              │                                          │
│             GND                                         │
│                                                         │
│  Bateria (+) ────[10kΩ]───┬─── GPIO 34 (ADC)          │
│                           │                             │
│                       [10kΩ]                            │
│                           │                             │
│  Bateria (-) ─────────────┴─── GND                     │
└─────────────────────────────────────────────────────────┘
```

**Tabela de Conexões:**

| ESP32 | Função |
|---|---|
| GPIO 34 | ADC para leitura de bateria |

**Divisor de Tensão para Bateria:**

```
Bateria (+) ───[10kΩ]───┬─── GPIO 34 (ADC)
                        │
                    [10kΩ]
                        │
Bateria (-) ───────────┴─── GND
```

**Cálculo da tensão real:**
```
Vreal = (leitura_ADC / 4095) × 3.3V × 2

Exemplo:
- leitura_ADC = 2000
- Vreal = (2000 / 4095) × 3.3 × 2
- Vreal = 0.488 × 3.3 × 2
- Vreal ≈ 3.22V
```

**Por que multiplicar por 2?**
- O divisor reduz a tensão pela metade
- Para obter o valor real, multiplicamos por 2
- Isso permite medir baterias de até ~6.6V (3.3V × 2)

---

## 🔌 Pinagem Detalhada - Concentrador ESP32

### NRF24L01+ (Hardware SPI)

```
┌─────────────────────────────────────────────────────────┐
│           ESP32 38 Pinos (Concentrador)                 │
│                                                         │
│  GPIO 4  ──────────────────────── CE   (NRF24)         │
│  GPIO 5  ──────────────────────── CSN  (NRF24)         │
│  GPIO 18 ──────────────────────── SCK  (Hardware SPI)  │
│  GPIO 23 ──────────────────────── MOSI (Hardware SPI)  │
│  GPIO 19 ──────────────────────── MISO (Hardware SPI)  │
│  3.3V    ──────────────────────── VCC  (NRF24)         │
│  GND     ──────────────────────── GND  (NRF24)         │
│                                                         │
│  [Capacitor 100µF entre VCC e GND do NRF24]            │
└─────────────────────────────────────────────────────────┘
```

**Tabela de Conexões:**

| ESP32 | NRF24L01+ | Função |
|---|---|---|
| GPIO 4 | CE | Chip Enable |
| GPIO 5 | CSN | Chip Select |
| GPIO 18 | SCK | Clock SPI |
| GPIO 23 | MOSI | Master Out Slave In |
| GPIO 19 | MISO | Master In Slave Out |
| 3.3V | VCC | Alimentação |
| GND | GND | Terra |

**Observações:**
- Mesma configuração do sensor
- Capacitor 100µF **obrigatório**
- Alimentação 3.3V estável

---

## 🔋 Alimentação

### Sensor ESP32

#### Opção 1: USB 5V (Desenvolvimento/Testes)

```
USB 5V ──→ ESP32 (via VIN ou pino 5V)
```

**Vantagens:**
- Simples para testes
- Não precisa se preocupar com bateria

**Desvantagens:**
- Não permite mobilidade
- Não economiza energia

#### Opção 2: Bateria LiPo 3.7V (Produção)

```
LiPo 3.7V ──→ TP4056 (carregador) ──→ AMS1117-3.3 ──→ ESP32 (3.3V)
                                         │
                                         └──→ NRF24 (3.3V)
```

**Componentes adicionais:**
- TP4056 (módulo carregador LiPo com USB)
- AMS1117-3.3 (regulador de tensão 3.3V)
- Bateria LiPo 18650 (3.7V, 2000-3000mAh)

**Consumo estimado:**

| Estado | Consumo | Duração |
|---|---|---|
| Deep sleep | ~10µA (ESP32) + ~1µA (NRF24) | Contínuo |
| Acordado (10s) | ~150mA (ESP32) + ~120mA (NRF24) + ~15mA (JSN) | 10s |
| Média com sleep 5min | ~2mA | - |

**Autonomia com bateria 2000mAh:**
```
Autonomia = 2000mAh / 2mA = 1000h ≈ 41 dias
```

**Dicas para economizar bateria:**
- Aumentar intervalo de sleep (300s = 5min, 600s = 10min)
- Reduzir número de leituras (3 em vez de 5)
- Usar `radio.powerDown()` antes de dormir
- Desativar Wi-Fi no sensor (só usa NRF24)
- Usar ESP32 com modo deep sleep real (não light sleep)

---

### Concentrador ESP32

#### USB 5V (Recomendado)

```
USB 5V ──→ ESP32 (via VIN ou pino 5V)
```

**Características:**
- Alimentação contínua
- Não precisa economizar bateria
- USB de qualidade (fonte oficial ou certificada)
- Fonte 5V 2A mínima (NRF24 PA LNA consome mais)

---

## 📏 Montagem Física

### Sensor ESP32

**Caixa sugerida:**
- Caixa plástica impermeável (IP65 ou superior)
- Tamanho mínimo: 10cm × 8cm × 5cm
- Furo para sensor JSN-SR04M (25mm diâmetro)
- Furo para antena NRF24 (opcional)

**Layout interno:**
```
┌─────────────────────────────┐
│  ┌──────┐                   │
│  │JSN-  │ ← Furo na tampa   │
│  │SR04M │                   │
│  └──────┘                   │
│                             │
│  ┌──────────┐  ┌─────────┐ │
│  │ ESP32    │  │ NRF24   │ │
│  │          │  │ + Cap   │ │
│  └──────────┘  └─────────┘ │
│                             │
│  [Bateria LiPo]             │
└─────────────────────────────┘
         ↓
    Fixar na tampa da caixa d'água
    (sensor apontando para baixo)
```

**Posicionamento na caixa d'água:**
- Sensor ultrassônico apontando para baixo
- Mínimo 10cm acima do nível máximo da água (zona cega do sensor)
- Centralizado na tampa
- Protegido contra respingos diretos
- Antena NRF24 voltada para o concentrador

### Concentrador ESP32

**Localização ideal:**
- Perto da caixa d'água (alcance NRF24)
- Perto de tomada USB
- Protegido contra umidade
- Antena NRF24 apontando para os sensores
- Longe de interferências (microondas, roteadores Wi-Fi)

---

## 🛒 Lista de Compras (Preços Estimados - Brasil)

### Sensor (por unidade)

| Item | Preço Estimado |
|---|---|
| ESP32 DevKit V1 (38 pinos) | R$ 35 - 50 |
| JSN-SR04M (ultrassônico impermeável) | R$ 25 - 35 |
| NRF24L01+ PA LNA (com antena) | R$ 30 - 40 |
| Capacitor 100µF 16V | R$ 1 |
| Resistor 4.7kΩ (5 un) | R$ 2 |
| Resistor 9.4kΩ ou 10kΩ (5 un) | R$ 2 |
| Resistor 10kΩ (5 un) | R$ 2 |
| Caixa plástica impermeável | R$ 15 - 25 |
| Fios jumper + conectores | R$ 10 |
| **Total por sensor** | **R$ 120 - 165** |

### Concentrador

| Item | Preço Estimado |
|---|---|
| ESP32 DevKit V1 (38 pinos) | R$ 35 - 50 |
| NRF24L01+ PA LNA (com antena) | R$ 30 - 40 |
| Capacitor 100µF 16V | R$ 1 |
| Cabo USB + fonte 5V 2A | R$ 20 - 30 |
| Caixa plástica | R$ 10 - 15 |
| **Total concentrador** | **R$ 95 - 135** |

### Backend

| Item | Preço Estimado |
|---|---|
| Raspberry Pi 3B+ (ou 4B) | R$ 250 - 400 |
| Cartão SD 32GB Classe 10 | R$ 30 - 40 |
| Fonte oficial 5V 2.5A | R$ 50 - 70 |
| Case com dissipador | R$ 30 - 50 |
| **Total backend** | **R$ 360 - 560** |

### Custo Total do Projeto (1 sensor + 1 concentrador + backend)

**Estimativa: R$ 575 - 860**

---

## 🔧 Ferramentas Necessárias

| Ferramenta | Função |
|---|---|
| Ferro de solda + estanho | Soldar componentes |
| Multímetro | Testar conexões e tensões |
| Alicate de corte | Cortar fios |
| Alicate de bico | Dobrar terminais |
| Chave Philips pequena | Parafusos da caixa |
| Cola quente | Fixar componentes na caixa |
| Fita isolante | Isolar conexões |
| Régua/Trena | Medir caixa d'água |
| Furadeira (opcional) | Furos na caixa |

---

## ⚠️ Cuidados Importantes

### Eletricidade Estática

- Usar pulseira antiestática ao manusear ESP32
- Trabalhar em superfície não condutiva
- Não tocar nos pinos diretamente
- Evitar trabalhar em carpetes (gera estática)

### Alimentação

- **Verificar polaridade** antes de ligar (inversão queima o ESP32)
- Usar fonte de qualidade (não usar carregadores de celular baratos)
- **Capacitor do NRF24 é OBRIGATÓRIO** (sem ele, módulo reinicia aleatoriamente)
- Não alimentar NRF24 com 5V (queima o módulo)
- Usar regulador 3.3V dedicado se necessário

### NRF24L01+

- Não alimentar com 5V (queima o módulo)
- Usar fios curtos (< 10cm) entre ESP32 e NRF24
- Manter afastado de fontes de interferência:
  - Roteadores Wi-Fi
  - Microondas
  - Telefones sem fio
  - Bluetooth
- Antena **não pode tocar em metal** (curto-circuita)
- Capacitor 100µF **obrigatório** entre VCC e GND

### JSN-SR04M

- Impermeável, mas **não submergir** o módulo eletrônico
- Manter limpo (poeira afeta precisão)
- Não pintar a superfície do transdutor
- Respeitar zona cega (mínimo 25cm do objeto)
- Não apontar para superfícies muito macias (absorvem som)

### Raspberry Pi

- Usar fonte oficial (fontes fracas causam corrupção do cartão SD)
- **Não remover cartão SD com o Pi ligado** (corrompe o sistema)
- Usar case com dissipador (superaquecimento reduz vida útil)
- Temperatura ideal: 40-60°C (acima de 70°C, reduzir carga)
- Fazer backup periódico do cartão SD

### ESP32

- GPIO 0, 2, 12, 15 têm restrições no boot (evitar usar)
- GPIO 34-39 são **somente entrada** (não têm pull-up)
- ADC é ruidoso (fazer média de várias leituras)
- Wi-Fi consome muita energia (desativar quando não usar)
- Deep sleep real economiza ~90% de energia

---

## 🔍 Testes Iniciais

### Teste 1: Verificar Alimentação

```bash
# Medir com multímetro
VCC do ESP32: deve ser 3.3V ± 0.1V
VCC do NRF24: deve ser 3.3V ± 0.1V
VCC do JSN-SR04M: deve ser 5V ± 0.2V
```

### Teste 2: Verificar Divisor de Tensão ECHO

```bash
# Com JSN-SR04M enviando pulso
# Medir no GPIO 25 (ponto após divisor)
# Deve ser ~3.3V (não 5V!)
```

### Teste 3: Verificar Divisor de Tensão Bateria

```bash
# Medir no ponto médio do divisor
# Deve ser metade da tensão da bateria
# Exemplo: bateria 4.2V → ponto médio 2.1V
```

### Teste 4: Verificar Comunicação NRF24

```bash
# No Serial Monitor do Arduino IDE
# Deve aparecer: "[NRF24] ✅ Inicializado e escutando."
# Se aparecer erro, verificar fiação e capacitor
```

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código fonte do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns