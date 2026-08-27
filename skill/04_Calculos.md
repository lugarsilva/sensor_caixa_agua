# Cálculos Geométricos para Caixas D'Água

## 🎯 Visão Geral

Este documento detalha todas as fórmulas matemáticas utilizadas para calcular o volume de água em caixas d'água de diferentes formatos. O sistema suporta três geometrias distintas:

| Formato | Código | Descrição | Aplicação |
|---|---|---|---|
| **0** | Retangular | Caixa com base retangular | Caixas de alvenaria, reservatórios industriais |
| **1** | Cilíndrica | Caixa com base circular uniforme | Caixas antigas, tanques industriais |
| **2** | Cônica (Tronco de Cone) | Caixa mais larga em cima, estreita embaixo | Caixas Fortlev, Tigre e similares |

---

## 📐 Conceitos Fundamentais

### Definições de Altura

Antes de calcular o volume, é essencial entender as três alturas utilizadas pelo sistema:

```
    ┌─────────────────────────┐  ← Tampa (Sensor)
    │                         │
    │    ╔═══════════════╗    │  ← Nível Máximo (alturaMinCm)
    │    ║               ║    │     (água com folga da boia)
    │    ║   ÁGUA        ║    │
    │    ║               ║    │
    │    ║               ║    │
    │    ║               ║    │  ← alturaUtil (altura útil)
    │    ║               ║    │
    │    ║               ║    │
    │    ║               ║    │
    │    ╚═══════════════╝    │
    │                         │
    └─────────────────────────┘  ← Fundo da Caixa (alturaMaxCm)
```

| Variável | Significado | Como Medir |
|---|---|---|
| `alturaMaxCm` | Distância do sensor ao fundo da caixa | Com a caixa VAZIA, medir do sensor até o fundo |
| `alturaMinCm` | Distância do sensor à água quando cheia | Com a caixa CHEIA, medir do sensor até a água |
| `alturaUtil` | Altura útil de água (`alturaMaxCm - alturaMinCm`) | Calculada automaticamente |

### Fórmulas Básicas

**Altura da água em tempo real:**
```
alturaAguaCm = alturaMaxCm - distanciaCm
```

Onde `distanciaCm` é a leitura atual do sensor ultrassônico.

**Altura útil:**
```
alturaUtil = alturaMaxCm - alturaMinCm
```

**Percentual de preenchimento:**
```
percentual = (alturaAguaCm / alturaUtil) × 100
```

### Proteções contra Valores Inválidos

```cpp
// Proteção 1: Altura negativa (leitura maior que alturaMaxCm)
if (alturaAguaCm < 0) alturaAguaCm = 0;

// Proteção 2: Altura maior que a útil (leitura menor que alturaMinCm)
if (alturaAguaCm > alturaUtil) alturaAguaCm = alturaUtil;

// Proteção 3: Divisão por zero
if (alturaUtil <= 0) return 0;
```

---

## 📦 Formato 0: Caixa Retangular

### Descrição

Caixa com base retangular, onde a área da seção transversal é constante em toda a altura.

```
    Vista Superior:
    ┌───────────────────┐
    │                   │
    │   larguraCm       │  comprimentoCm
    │                   │
    └───────────────────┘
    
    Vista Lateral:
    ┌───────────────────┐
    │                   │
    │   água            │  alturaAguaCm
    │                   │
    └───────────────────┘
```

### Fórmula do Volume

```
Volume = alturaAguaCm × larguraCm × comprimentoCm
```

**Em litros:**
```
Volume (L) = (alturaAguaCm × larguraCm × comprimentoCm) / 1000
```

### Código C++

```cpp
float calcularVolumeLitros_Retangular(float alturaAguaCm, const CaixaPerfil &perfil) {
  float volumeCm3 = alturaAguaCm * perfil.larguraCm * perfil.comprimentoCm;
  return volumeCm3 / 1000.0;
}
```

### Exemplo Prático

**Configuração:**
- `larguraCm` = 100 cm
- `comprimentoCm` = 80 cm
- `alturaMaxCm` = 120 cm
- `alturaMinCm` = 20 cm
- Leitura atual do sensor: `distanciaCm` = 60 cm

**Cálculos:**
```
alturaAguaCm = 120 - 60 = 60 cm
alturaUtil = 120 - 20 = 100 cm
percentual = (60 / 100) × 100 = 60%

Volume = 60 × 100 × 80 = 480.000 cm³
Volume = 480.000 / 1000 = 480 L
```

### Configuração via MQTT

```json
{
  "sensorId": 1,
  "formato": 0,
  "larguraCm": 100.0,
  "comprimentoCm": 80.0,
  "alturaMaxCm": 120.0,
  "alturaMinCm": 20.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

---

## 🛢️ Formato 1: Caixa Cilíndrica Perfeita

### Descrição

Caixa com base circular e diâmetro constante em toda a altura (cilindro perfeito).

```
    Vista Superior:
         ╭───────╮
        ╱         ╲
       │     ●     │  diametroCm
        ╲         ╱
         ╰───────╯
    
    Vista Lateral:
    ┌───────────────────┐
    │                   │
    │   água            │  alturaAguaCm
    │                   │
    └───────────────────┘
```

### Fórmula do Volume

**Área da base:**
```
raio = diametroCm / 2
areaBase = π × raio²
```

**Volume:**
```
Volume = areaBase × alturaAguaCm
Volume = π × raio² × alturaAguaCm
```

**Em litros:**
```
Volume (L) = (π × raio² × alturaAguaCm) / 1000
```

### Código C++

```cpp
float calcularVolumeLitros_Cilindrica(float alturaAguaCm, const CaixaPerfil &perfil) {
  float raio = perfil.diametroSuperiorCm / 2.0;
  float volumeCm3 = 3.14159 * raio * raio * alturaAguaCm;
  return volumeCm3 / 1000.0;
}
```

### Exemplo Prático

**Configuração:**
- `diametroSuperiorCm` = 100 cm
- `alturaMaxCm` = 150 cm
- `alturaMinCm` = 20 cm
- Leitura atual: `distanciaCm` = 75 cm

**Cálculos:**
```
raio = 100 / 2 = 50 cm
alturaAguaCm = 150 - 75 = 75 cm
alturaUtil = 150 - 20 = 130 cm
percentual = (75 / 130) × 100 = 57.7%

Volume = π × 50² × 75
Volume = 3.14159 × 2500 × 75
Volume = 589.048 cm³
Volume = 589.048 / 1000 = 589 L
```

### Configuração via MQTT

```json
{
  "sensorId": 1,
  "formato": 1,
  "diametroSuperiorCm": 100.0,
  "alturaMaxCm": 150.0,
  "alturaMinCm": 20.0,
  "sleepTimeSec": 300,
  "numLeituras": 5
}
```

---

## 🏺 Formato 2: Caixa Cônica (Tronco de Cone) ⭐

### Descrição

Caixa com base circular, mas com diâmetros diferentes no topo e na base. É o formato mais comum em caixas d'água residenciais brasileiras (Fortlev, Tigre, etc.).

```
    Vista Superior:
         ╭───────────╮
        ╱             ╲
       │       ●       │  diametroSuperiorCm (maior)
        ╲             ╱
         ╰───────────╯
    
    Vista Lateral:
    ╲─────────────────╱
     ╲               ╱
      ╲   água      ╱   alturaAguaCm
       ╲           ╱
        ╲─────────╱
    
         ╰───────╯
      diametroInferiorCm (menor)
```

### Por que é diferente?

Em uma caixa cônica, a área da seção transversal **varia conforme a altura**. Quanto mais baixo o nível da água, menor a área. Por isso, a fórmula do cilindro não se aplica.

### Fórmula do Volume do Tronco de Cone

A fórmula matemática do volume de um tronco de cone é:

```
V = (π × h / 3) × (R² + R × r + r²)
```

Onde:
- `h` = altura da água
- `R` = raio na superfície da água
- `r` = raio da base (fundo da caixa)

### Determinando o Raio na Superfície da Água

Como o raio varia linearmente com a altura, usamos **interpolação linear**:

```
r_agua = r_inf + (r_sup - r_inf) × (alturaAguaCm / alturaUtil)
```

Onde:
- `r_inf` = raio da base (fundo) = `diametroInferiorCm / 2`
- `r_sup` = raio do topo = `diametroSuperiorCm / 2`
- `r_agua` = raio na altura atual da água

### Fórmula Completa

```
r_inf = diametroInferiorCm / 2
r_sup = diametroSuperiorCm / 2
r_agua = r_inf + (r_sup - r_inf) × (alturaAguaCm / alturaUtil)

Volume = (π × alturaAguaCm / 3) × (r_inf² + r_inf × r_agua + r_agua²)

Volume (L) = Volume / 1000
```

### Código C++

```cpp
float calcularVolumeLitros_Conica(float alturaAguaCm, const CaixaPerfil &perfil) {
  float alturaUtil = perfil.alturaMaxCm - perfil.alturaMinCm;
  if (alturaUtil <= 0) return 0;
  
  float r_inf = perfil.diametroInferiorCm / 2.0;
  float r_sup = perfil.diametroSuperiorCm / 2.0;
  
  // Interpolação linear do raio na altura da água
  float r_agua = r_inf + (r_sup - r_inf) * (alturaAguaCm / alturaUtil);
  
  // Fórmula do tronco de cone
  float volumeCm3 = (3.14159 * alturaAguaCm / 3.0) * 
                    ((r_inf * r_inf) + (r_inf * r_agua) + (r_agua * r_agua));
  
  return volumeCm3 / 1000.0;
}
```

### Exemplo Prático (Fortlev 1000L)

**Configuração:**
- `diametroSuperiorCm` = 152 cm (boca)
- `diametroInferiorCm` = 116 cm (base)
- `alturaMaxCm` = 97 cm (sensor ao fundo)
- `alturaMinCm` = 31 cm (sensor à água cheia)
- Leitura atual: `distanciaCm` = 48 cm

**Cálculos passo a passo:**

```
Passo 1: Altura da água
  alturaAguaCm = 97 - 48 = 49 cm

Passo 2: Altura útil
  alturaUtil = 97 - 31 = 66 cm

Passo 3: Percentual
  percentual = (49 / 66) × 100 = 74.2%

Passo 4: Raios
  r_inf = 116 / 2 = 58 cm
  r_sup = 152 / 2 = 76 cm

Passo 5: Raio na altura da água (interpolação)
  r_agua = 58 + (76 - 58) × (49 / 66)
  r_agua = 58 + 18 × 0.7424
  r_agua = 58 + 13.36
  r_agua = 71.36 cm

Passo 6: Volume (tronco de cone)
  Volume = (π × 49 / 3) × (58² + 58 × 71.36 + 71.36²)
  Volume = (3.14159 × 49 / 3) × (3364 + 4138.88 + 5092.25)
  Volume = 51.31 × 12595.13
  Volume = 646.254 cm³

Passo 7: Converter para litros
  Volume = 646.254 / 1000 = 646 L
```

**Resultado final:**
- Volume: **646 L**
- Percentual: **74.2%**
- Status: **normal**

### Comparação: Cilindro vs Tronco de Cone

Se usássemos a fórmula do cilindro (errado) para a mesma caixa:
```
Volume cilindro = π × 76² × 49 = 888.600 cm³ = 888 L
```

**Diferença:** 888 - 646 = **242 L de erro!** (37% a mais)

Isso demonstra a importância de usar a fórmula correta para caixas cônicas.

### Configuração via MQTT (Fortlev 1000L)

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

---

## 📏 Medidas de Caixas Comerciais

### Fortlev

| Modelo | Diâm. Superior (cm) | Diâm. Inferior (cm) | Altura Total (cm) | alturaMinCm Sugerido |
|---|---|---|---|---|
| **310L** | 104 | 89 | 69 | 31 |
| **500L** | 124 | 95 | 72 | 31 |
| **750L** | 138 | 105 | 89 | 31 |
| **1000L** | 152 | 116 | 97 | 31 |
| **1500L** | 168 | 128 | 115 | 31 |
| **2000L** | 185 | 140 | 130 | 31 |

### Tigre

| Modelo | Diâm. Superior (cm) | Diâm. Inferior (cm) | Altura Total (cm) | alturaMinCm Sugerido |
|---|---|---|---|---|
| **310L** | 104 | 81 | 64 | 31 |
| **500L** | 121 | 98 | 72 | 31 |
| **750L** | 131 | 105 | 86 | 31 |
| **1000L** | 145 | 106 | 100 | 31 |
| **1500L** | 165 | 120 | 118 | 31 |
| **2000L** | 180 | 135 | 135 | 31 |

### Como Determinar o `alturaMinCm`

O `alturaMinCm` representa a distância do sensor até a água quando a caixa está no nível máximo seguro. É composto por:

```
alturaMinCm = "pescoço" da caixa + folga da boia
```

**Exemplo Fortlev 1000L:**
- "Pescoço" (parte superior estreita): 21 cm
- Folga recomendada da boia: 10 cm
- **alturaMinCm = 21 + 10 = 31 cm**

**Por que a folga?**
- Evita que a água encoste no sensor ultrassônico
- Respeita a zona cega do sensor (2-10 cm)
- Permite margem para a boia mecânica atuar

---

## 🔗 Sistema de Caixas Interligadas

### Descrição

Quando múltiplas caixas d'água são interligadas na parte inferior, elas compartilham o mesmo nível de água. Nesse caso, o volume total do sistema é a soma dos volumes de cada caixa individual naquele nível comum de água.

Para caixas cilindricas de mesma altura, esse cálculo pode ser simplificado tratando o sistema como um único cilindro equivalente.

### Cálculo do Volume Total

Dadas n caixas cilíndricas com diâmetros d₁, d₂, ..., dₙ e mesma altura H, o volume total para uma altura de água h (medida do fundo) é:

```
V_total = Σ [π × (d_i/2)² × h] = π × h × Σ [(d_i/2)²]
```

Este é equivalente ao volume de um único cilindro com diâmetro equivalente D_eq, onde:

```
D_eq = √(Σ [d_i²])
```

### Configuração no Sistema

Para usar esse sistema com um único sensor (que mede o nível comum de água):

1. Calcule o diâmetro equivalente: D_eq = √(Σ [d_i²])
2. Configure o sensor como uma caixa **cilíndrica perfeita** (formato = 1) com:
   - `diametroSuperiorCm` = D_eq
   - `diametroInferiorCm` = D_eq
   - `alturaMaxCm` = altura total das caixas (mesma para todas)
   - `alturaMinCm` = distância do sensor à água quando cheia (folga de segurança)

### Exemplo: Seu Sistema (2×1000L + 1×500L Acqualimp)

**Dados fornecidos:**
- Caixa 1000L: diametro = 138 cm, altura = 70 cm (2 unidades)
- Caixa 500L: diametro = 107 cm, altura = 70 cm (1 unidade)

**Cálculo do diâmetro equivalente:**
```
D_eq = √(2 × 138² + 1 × 107²)
     = √(2 × 19044 + 11449)
     = √(38088 + 11449)
     = √49537
     ≈ 222.57 cm
```

**Configuração MQTT para o sensor:**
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

**Observações importantes:**
- Essa abordagem funciona perfeitamente quando todas as caixas interligadas têm a **mesma altura**.
- Para caixas de alturas diferentes ou interligações mais complexas, pode ser necessário calcular o volume somando as contribuições individuais de cada caixa (o que exigiria modificação no firmware).
- O `alturaMinCm` deve ser ajustado de acordo com a instalação física do sensor (geralmente entre 5-15 cm, respeitando a zona cega do sensor ultrassônico).

### Flexibilidade para Diferentes Cenários

O sistema mantém total flexibilidade para:
- **Sensores múltiplos**: Cada sensor pode monitorar um sistema interligado diferente
- **Tipos de caixa misturados**: Em um mesmo sistema interligado, é possível ter caixas retangulares, cilíndricas e cônicas, desde que o cálculo do volume total seja adaptado (neste caso, recomendamos calcular o volume de cada caixa individualmente e somar)
- **Expansão futura**: Fácil de adicionar ou remover caixas do sistema interligado recalculando D_eq

---

## 🎯 Filtro de Leituras (Descarte de Outliers)

### Por que filtrar?

O sensor ultrassônico pode gerar leituras espúrias devido a:
- Ondulações na superfície da água
- Interferências eletromagnéticas
- Condensação no transdutor
- Objetos flutuantes na água

### Algoritmo Implementado

```cpp
float lerDistanciaComFiltro(int numLeituras) {
  float leituras[numLeituras];
  int validas = 0;
  
  // Coleta múltiplas leituras
  for (int i = 0; i < numLeituras; i++) {
    float d = lerDistanciaCm();
    
    // Descarta leituras fora do range válido
    if (d > 0 && d < 500) {
      leituras[validas++] = d;
    }
    delay(60);  // Intervalo entre leituras
  }
  
  if (validas == 0) return -1.0;  // Nenhuma leitura válida
  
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
  
  // Descarta maior e menor se tiver 3+ leituras
  int inicio = 0, fim = validas;
  if (validas >= 3) {
    inicio = 1;
    fim = validas - 1;
  }
  
  // Calcula média das leituras válidas
  float soma = 0;
  for (int i = inicio; i < fim; i++) {
    soma += leituras[i];
  }
  
  return soma / (fim - inicio);
}
```

### Exemplo de Funcionamento

**Leituras brutas (5 amostras):**
```
[48.2, 48.5, 120.0, 48.3, 48.4]
              ↑
         outlier (erro)
```

**Após ordenação:**
```
[48.2, 48.3, 48.4, 48.5, 120.0]
```

**Descarta maior e menor:**
```
[48.3, 48.4, 48.5]
```

**Média final:**
```
(48.3 + 48.4 + 48.5) / 3 = 48.4 cm ✓
```

### Parâmetros Configuráveis

| Parâmetro | Valor Padrão | Descrição |
|---|---|---|
| `numLeituras` | 5 | Número de amostras por ciclo |
| Range mínimo | 0 cm | Leituras abaixo são descartadas |
| Range máximo | 500 cm | Leituras acima são descartadas |
| Delay entre leituras | 60 ms | Tempo entre amostras |
| Descarte de extremos | Sim | Remove maior e menor se ≥3 leituras |

---

## 📊 Determinação de Status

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

---

## 📊 Tabela de Conversão Rápida

### Para Fortlev 1000L (formato cônico)

| Leitura (cm) | Altura Água (cm) | Percentual | Volume (L) | Status |
|---|---|---|---|---|
| 31 | 66 | 100% | 900 | cheia |
| 40 | 57 | 86% | 780 | cheia |
| 48 | 49 | 74% | 646 | normal |
| 55 | 42 | 64% | 537 | normal |
| 64 | 33 | 50% | 405 | normal |
| 75 | 22 | 33% | 257 | baixo |
| 84 | 13 | 20% | 144 | baixo |
| 90 | 7 | 11% | 76 | critico |
| 97 | 0 | 0% | 0 | critico |

---

## 🧮 Resumo das Fórmulas

### Fórmulas Universais (todos os formatos)

```
alturaAguaCm = alturaMaxCm - distanciaCm
alturaUtil = alturaMaxCm - alturaMinCm
percentual = (alturaAguaCm / alturaUtil) × 100
```

### Fórmulas por Formato

**Formato 0 (Retangular):**
```
Volume = alturaAguaCm × larguraCm × comprimentoCm
```

**Formato 1 (Cilíndrica):**
```
raio = diametroCm / 2
Volume = π × raio² × alturaAguaCm
```

**Formato 2 (Cônica):**
```
r_inf = diametroInferiorCm / 2
r_sup = diametroSuperiorCm / 2
r_agua = r_inf + (r_sup - r_inf) × (alturaAguaCm / alturaUtil)
Volume = (π × alturaAguaCm / 3) × (r_inf² + r_inf × r_agua + r_agua²)
```

**Conversão para litros:**
```
Volume (L) = Volume (cm³) / 1000
```

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [05_Seguranca.md](05_Seguranca.md) - Boas práticas de segurança
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código fonte do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns