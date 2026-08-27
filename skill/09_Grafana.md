# Configuração do Dashboard Grafana

## 🎯 Visão Geral

Este documento detalha a instalação, configuração e criação de dashboards no Grafana para visualizar os dados do sistema de monitoramento de caixa d'água. O Grafana é executado no Raspberry Pi e acessado via navegador web.

---

## 📋 Índice

1. [Instalação no DietPi](#instalação-no-dietpi)
2. [Configuração Inicial](#configuração-inicial)
3. [Instalação do Plugin SQLite](#instalação-do-plugin-sqlite)
4. [Configuração do Data Source](#configuração-do-data-source)
5. [Criação de Painéis](#criação-de-painéis)
6. [Organização do Dashboard](#organização-do-dashboard)
7. [Acesso Remoto](#acesso-remoto)
8. [Troubleshooting](#troubleshooting)

---

## 🛠️ Instalação no DietPi

### Via dietpi-software (Recomendado)

```bash
# Abre o menu de software
dietpi-software

# Navega até "Search" e digita: Grafana
# Marca com Barra de Espaço
# Pressiona Tab até "OK" e instala
```

### Verificação da Instalação

```bash
# Verifica se o serviço está rodando
systemctl status grafana-server

# Deve mostrar "active (running)"
```

---

## ⚙️ Configuração Inicial

### Descobrir a Porta do Grafana

O DietPi pode configurar o Grafana em uma porta diferente da padrão (3000). Verifique:

```bash
ss -tlnp | grep grafana
```

**Saída esperada:**
```
LISTEN 0 4096 *:3001 *:* users:(("grafana",pid=545,fd=31))
```

**Nota:** Neste exemplo, a porta é **3001** (não 3000). Anote a porta para acessar.

### Configurar para Escutar em Todas as Interfaces

Por padrão, o Grafana pode estar configurado para aceitar conexões apenas do localhost. Para acessar de outros dispositivos:

```bash
nano /etc/grafana/grafana.ini
```

Procure pela seção `[server]` e altere:

```ini
[server]
# Descomente e altere para 0.0.0.0
http_addr = 0.0.0.0
http_port = 3001  # Use a porta que apareceu no comando ss
```

Salve (`Ctrl+O`, `Enter`, `Ctrl+X`) e reinicie:

```bash
systemctl restart grafana-server
```

### Primeiro Acesso

1. Abra o navegador em outro computador
2. Acesse: `http://<IP_DO_RASPBERRY>:3001`
3. Login padrão:
   - **Usuário:** `admin`
   - **Senha:** `admin`
4. O Grafana pedirá para trocar a senha

### Reset de Senha (Se Necessário)

Se a senha padrão não funcionar:

```bash
# Método 1: grafana-cli
grafana-cli --homepath /usr/share/grafana admin reset-admin-password NovaSenhaForte123!

# Reinicie o serviço
systemctl restart grafana-server
```

**Nota:** O parâmetro `--homepath /usr/share/grafana` é necessário no DietPi.

---

## 🔌 Instalação do Plugin SQLite

O Grafana não lê SQLite nativamente. É necessário instalar o plugin `frser-sqlite-datasource`.

### Instalação

```bash
# Instala o plugin
grafana-cli --homepath /usr/share/grafana plugins install frser-sqlite-datasource

# Reinicia o Grafana
systemctl restart grafana-server

# Verifica se foi instalado
grafana-cli --homepath /usr/share/grafana plugins ls
```

**Saída esperada:**
```
frser-sqlite-datasource @ 3.x.x
```

---

## 🗄️ Configuração do Data Source

### Passo a Passo

1. No menu lateral do Grafana, clique em **Connections** → **Data Sources**
2. Clique no botão azul **Add data source**
3. Na barra de busca, digite: `SQLite`
4. Clique no plugin **"SQLite"** (do autor `frser`)
5. Preencha as configurações:

```
Name: Caixa Agua DB
Path: /opt/caixa_agua/caixa_agua.db
```

6. Role até o final e clique em **Save & Test**
7. Deve aparecer: ✅ **"Database OK"**

### ⚠️ Problema Comum: Permissões

Se aparecer erro de permissão:

```bash
# Dá permissão para o usuário do Grafana ler o banco
chmod 666 /opt/caixa_agua/caixa_agua.db
chmod 755 /opt/caixa_agua
```

---

## 📊 Criação de Painéis

### ⚠️ IMPORTANTE: Coluna de Tempo

O Grafana espera que a coluna de tempo se chame exatamente `time` (minúsculo).

**Problema:** `time` é uma função reservada do SQLite.

**Solução:** Usar aspas duplas para escapar:

```sql
SELECT 
  recebido_em AS "time",  -- ← Aspas duplas são OBRIGATÓRIAS
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

**Alternativa:** Usar outro nome:

```sql
SELECT 
  recebido_em AS timestamp,  -- ← Sem aspas, nome diferente
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

**Configuração no Grafana:**
- Se usar `AS "time"` → não precisa configurar nada
- Se usar `AS timestamp` → em **Query options → Time column**, digite: `timestamp`

---

### Painel 1: Gráfico de Histórico (Time Series)

Este é o painel principal, mostrando a evolução do volume ao longo do tempo.

#### Query SQL

```sql
SELECT 
  recebido_em AS "time",
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

#### Configuração do Painel

1. **Visualization:** `Time series`
2. **Format:** `Time series` (⚠️ CRUCIAL! Deve estar em "Time series", não "Table")
3. **Title:** `Histórico de Volume - Sensor 1`

#### Formatação (Painel Direito)

**Graph styles:**
- Line width: `2`
- Fill opacity: `10`
- Point size: `5`

**Axis:**
- Label: `Volume (Litros)`
- Unit: `Volume → Liters (L)`

**Legend:**
- Show legend: `ON`
- Mode: `List`

**Time Range (canto superior direito):**
- `Last 6 hours` ou `Last 24 hours`

---

### Painel 2: Medidor de Nível (Gauge)

Mostra o percentual atual como um medidor circular.

#### Query SQL

```sql
SELECT 
  timestamp AS "time",
  percentual AS "Nível (%)"
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp DESC
LIMIT 1
```

#### Configuração do Painel

1. **Visualization:** `Gauge`
2. **Title:** `Nível Atual - Sensor 1`

#### Formatação

**Standard options:**
- Unit: `Misc → Percent (0-100)`
- Min: `0`
- Max: `100`
- Decimals: `1`

**Thresholds:**
```
Base: 0    → Vermelho (crítico)
20        → Amarelo (baixo)
50        → Verde (normal)
90        → Azul (cheia)
```

**Value options:**
- Show: `Gauge`

---

### Painel 3: Volume Atual (Stat)

Mostra o volume atual em destaque.

#### Query SQL

```sql
SELECT 
  timestamp AS "time",
  volume_litros AS "Volume Atual"
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp DESC
LIMIT 1
```

#### Configuração do Painel

1. **Visualization:** `Stat`
2. **Title:** `Volume Atual - Sensor 1`

#### Formatação

**Standard options:**
- Unit: `Volume → Liters (L)`
- Decimals: `1`

**Value options:**
- Color mode: `Value`
- Graph mode: `None`

**Text size:**
- Title: `100%`
- Value: `150%`

---

### Painel 4: Status Atual (Stat com Cores)

Mostra o status atual com cores.

#### Query SQL

```sql
SELECT 
  timestamp AS "time",
  status AS "Status"
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp DESC
LIMIT 1
```

#### Configuração do Painel

1. **Visualization:** `Stat`
2. **Title:** `Status Atual - Sensor 1`

#### Formatação

**Value mappings:**
```
cheia   → 🟢 Cheia
normal  → 🔵 Normal
baixo   → 🟡 Baixo
critico → 🔴 Crítico
```

**Thresholds:**
```
Base: 0  → Cinza
```

**Color mode:** `Background`

---

### Painel 5: Monitor de Bateria (Time Series)

Mostra a evolução da tensão da bateria.

#### Query SQL

```sql
SELECT 
  recebido_em AS "time",
  tensao_bateria_v AS "Tensão (V)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

#### Configuração do Painel

1. **Visualization:** `Time series`
2. **Title:** `Tensão da Bateria - Sensor 1`

#### Formatação

**Standard options:**
- Unit: `Voltage → Volt (V)`
- Decimals: `2`

**Thresholds:**
```
Base: 0    → Vermelho (bateria morta)
3.3       → Amarelo (bateria fraca)
3.7       → Verde (bateria boa)
```

**Axis:**
- Min: `2.5`
- Max: `4.5`

---

### Painel 6: Tabela de Histórico

Mostra as últimas leituras em formato de tabela.

#### Query SQL

```sql
SELECT 
  datetime(timestamp, 'unixepoch', 'localtime') AS "Data e Hora",
  distancia_cm AS "Distância (cm)",
  volume_litros AS "Volume (L)",
  percentual AS "Nível (%)",
  status AS "Status",
  tensao_bateria_v AS "Bateria (V)"
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp DESC
LIMIT 20
```

#### Configuração do Painel

1. **Visualization:** `Table`
2. **Title:** `Últimas Leituras - Sensor 1`

#### Formatação

**Overrides (para cada coluna):**

**Data e Hora:**
- Unit: `DateTime → YYYY-MM-DD HH:mm:ss`

**Volume (L):**
- Unit: `Volume → Liters (L)`
- Decimals: `1`

**Nível (%):**
- Unit: `Misc → Percent (0-100)`
- Decimals: `1`

**Bateria (V):**
- Unit: `Voltage → Volt (V)`
- Decimals: `2`

**Thresholds para Status:**
```
cheia   → Verde
normal  → Azul
baixo   → Amarelo
critico → Vermelho
```

---

### Painel 7: Múltiplos Sensores no Mesmo Gráfico

Se você tem mais de um sensor, pode mostrar todos no mesmo gráfico.

#### Query SQL

```sql
SELECT 
  recebido_em AS "time",
  CASE WHEN sensor_id = 1 THEN volume_litros ELSE NULL END AS "Sensor 1",
  CASE WHEN sensor_id = 2 THEN volume_litros ELSE NULL END AS "Sensor 2",
  CASE WHEN sensor_id = 3 THEN volume_litros ELSE NULL END AS "Sensor 3"
FROM leituras
ORDER BY recebido_em ASC
```

#### Configuração do Painel

1. **Visualization:** `Time series`
2. **Title:** `Histórico de Volume - Todos os Sensores`

#### Formatação

**Standard options:**
- Unit: `Volume → Liters (L)`

**Legend:**
- Show legend: `ON`
- Mode: `List`

---

### Painel 8: Histórico de Boots do Raspberry

Mostra quando o Raspberry Pi reiniciou.

#### Query SQL

```sql
SELECT 
  datetime(timestamp, 'unixepoch', 'localtime') AS "Data e Hora",
  hostname AS "Hostname",
  ip_local AS "IP Local",
  ip_publico AS "IP Público",
  uptime AS "Uptime no Boot"
FROM boot_events
ORDER BY timestamp DESC
LIMIT 10
```

#### Configuração do Painel

1. **Visualization:** `Table`
2. **Title:** `Histórico de Boots - Raspberry Pi`

---

## 🎨 Organização do Dashboard

### Layout Recomendado

```
┌─────────────────────────────────────────────────────────────┐
│  [Gauge Nível]  [Stat Volume]  [Stat Status]  [Bateria]    │  ← Linha 1
├─────────────────────────────────────────────────────────────┤
│                                                             │
│              [Gráfico Histórico de Volume]                  │  ← Linha 2
│                                                             │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│              [Tabela Últimas Leituras]                      │  ← Linha 3
│                                                             │
├─────────────────────────────────────────────────────────────┤
│                                                             │
│              [Histórico de Boots]                           │  ← Linha 4
│                                                             │
└─────────────────────────────────────────────────────────────┘
```

### Como Organizar

1. Clique em **Edit** no dashboard
2. Arraste os painéis para reorganizar
3. Redimensione arrastando os cantos
4. Clique em **Save dashboard** (ícone de disquete)

### Dica: Modo Fullscreen

Para visualizar o dashboard em tela cheia (ideal para TV ou monitor dedicado):

1. Abra o dashboard
2. Pressione `F11` (fullscreen do navegador)
3. Ou clique no ícone de fullscreen no canto superior direito

---

## 🌐 Acesso Remoto

### Opção 1: DuckDNS + Port Forwarding (Simples)

#### Configurar DuckDNS

```bash
# Via dietpi-software
dietpi-software

# Search: DuckDNS
# Marca e instala
# Durante instalação, digite:
# - Domain: seu-dominio (sem .duckdns.org)
# - Token: seu-token-do-duckdns
```

#### Configurar Port Forwarding no Roteador

1. Acesse o roteador (geralmente `192.168.1.1`)
2. Procure por "Port Forwarding" ou "Redirecionamento de Porta"
3. Crie nova regra:

```
Nome: Grafana
IP Interno: <IP_DO_RASPBERRY>
Porta Interna: 3001
Porta Externa: 3001
Protocolo: TCP
```

#### Acessar Remotamente

```
http://seu-dominio.duckdns.org:3001
```

### Opção 2: Cloudflare Tunnel (Mais Seguro)

**Vantagens:**
- ✅ Não precisa abrir portas no roteador
- ✅ Criptografia ponta a ponta
- ✅ Proteção contra DDoS

**Desvantagens:**
- ⚠️ Configuração mais complexa

Se quiser implementar, posso fornecer um guia separado.

---

## 🐛 Troubleshooting

### Problema: Coluna "time" Vazia no Gráfico

**Sintoma:** Gráfico não aparece, coluna time em branco

**Causa:** `time` é palavra reservada do SQLite

**Solução 1:** Usar aspas duplas

```sql
SELECT 
  recebido_em AS "time",  -- ← Aspas duplas
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

**Solução 2:** Usar outro nome

```sql
SELECT 
  recebido_em AS timestamp,  -- ← Nome diferente
  volume_litros AS "Sensor 1 (L)"
FROM leituras
WHERE sensor_id = 1
ORDER BY recebido_em ASC
```

E configurar em **Query options → Time column**: `timestamp`

---

### Problema: Data com Ano Errado (1806)

**Sintoma:** Data aparece como `1806-06-18` em vez de `2026-07-16`

**Causa:** Grafana interpretando timestamp como microssegundos em vez de segundos

**Solução:** NÃO multiplicar por 1000

```sql
-- ❌ ERRADO
SELECT (timestamp * 1000) AS "time"

-- ✅ CORRETO
SELECT timestamp AS "time"
```

---

### Problema: Grafana Não Abre no Navegador

**Sintoma:** Serviço ativo mas não acessa pelo navegador

**Diagnóstico 1:** Verificar porta

```bash
ss -tlnp | grep grafana
```

Se aparecer `127.0.0.1:3001`, está escutando apenas no localhost.

**Solução:** Editar `/etc/grafana/grafana.ini`

```ini
[server]
http_addr = 0.0.0.0  # ← Escuta em todas as interfaces
http_port = 3001
```

Reiniciar:
```bash
systemctl restart grafana-server
```

**Diagnóstico 2:** Firewall bloqueando

```bash
# Liberar porta no iptables
iptables -I INPUT -p tcp --dport 3001 -j ACCEPT

# Salvar regras
apt install iptables-persistent -y
netfilter-persistent save
```

---

### Problema: Senha Admin Não Funciona

**Sintoma:** Login com `admin/admin` não funciona

**Solução:**

```bash
# Reset de senha
grafana-cli --homepath /usr/share/grafana admin reset-admin-password NovaSenha123!

systemctl restart grafana-server
```

**Alternativa (SQLite direto):**

```bash
apt install apache2-utils -y
HASH=$(htpasswd -nbBC 10 "" "NovaSenha123!" | tr -d ':\n' | cut -c 2-)
sqlite3 /var/lib/grafana/grafana.db "UPDATE user SET password = '$HASH' WHERE login = 'admin';"
systemctl restart grafana-server
```

---

### Problema: Gráfico Não Aparece Mesmo com Dados

**Sintoma:** Query retorna dados mas gráfico vazio

**Soluções:**

1. **Verificar Visualization:**
   - Deve ser `Time series`, não `Table` ou `Stat`

2. **Verificar Format:**
   - Em **Query options**, Format deve ser `Time series`

3. **Verificar Time Range:**
   - No canto superior direito, mudar para `Last 24 hours` ou `Last 7 days`

4. **Forçar tipo da coluna:**
   - Vá em **Transform** → **Add transformation**
   - Escolha **Convert field type**
   - Field: `time`
   - Type: `Time`

---

### Problema: Plugin SQLite Não Aparece

**Sintoma:** Não encontra "SQLite" na lista de data sources

**Solução:**

```bash
# Reinstalar plugin
grafana-cli --homepath /usr/share/grafana plugins install frser-sqlite-datasource

systemctl restart grafana-server

# Verificar instalação
grafana-cli --homepath /usr/share/grafana plugins ls
```

---

### Problema: Erro de Permissão no Banco

**Sintoma:** "Database OK" não aparece, erro de permissão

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

## 📋 Checklist de Configuração

### Instalação

- [ ] Grafana instalado via `dietpi-software`
- [ ] Serviço rodando: `systemctl status grafana-server`
- [ ] Porta descoberta: `ss -tlnp | grep grafana`
- [ ] Configurado para escutar em `0.0.0.0`
- [ ] Senha do admin alterada

### Plugin SQLite

- [ ] Plugin instalado: `grafana-cli plugins install frser-sqlite-datasource`
- [ ] Grafana reiniciado após instalação
- [ ] Plugin listado: `grafana-cli plugins ls`

### Data Source

- [ ] Data source criado: "Caixa Agua DB"
- [ ] Path correto: `/opt/caixa_agua/caixa_agua.db`
- [ ] Teste passou: "Database OK"
- [ ] Permissões corretas: `chmod 666`

### Dashboards

- [ ] Painel de histórico criado (Time series)
- [ ] Painel de nível atual criado (Gauge)
- [ ] Painel de volume atual criado (Stat)
- [ ] Painel de status criado (Stat com cores)
- [ ] Painel de bateria criado (Time series)
- [ ] Painel de tabela criado (Table)
- [ ] Dashboard salvo

### Acesso Remoto (Opcional)

- [ ] DuckDNS configurado
- [ ] Port forwarding configurado no roteador
- [ ] Acesso remoto testado pelo celular (4G/5G)

---

## 💡 Dicas Avançadas

### Dica 1: Variáveis do Dashboard

Para facilitar a troca entre sensores, crie uma variável:

1. Vá em **Dashboard settings** (ícone de engrenagem)
2. **Variables** → **Add variable**
3. Configure:

```
Name: sensor
Type: Query
Data source: Caixa Agua DB
Query: SELECT DISTINCT sensor_id FROM leituras ORDER BY sensor_id
Multi-value: OFF
Include All option: OFF
```

4. Use a variável nas queries:

```sql
SELECT 
  recebido_em AS "time",
  volume_litros AS "Volume (L)"
FROM leituras
WHERE sensor_id = $sensor
ORDER BY recebido_em ASC
```

5. Aparecerá um seletor no topo do dashboard para escolher o sensor

---

### Dica 2: Anotações no Gráfico

Para marcar eventos importantes (ex: manutenção, queda de energia):

1. Vá em **Dashboard settings** → **Annotations**
2. **Add annotation query**
3. Configure:

```sql
SELECT 
  timestamp * 1000 AS time,  -- ← Anotações precisam de milissegundos
  'Manutenção' AS text,
  'Realizada limpeza da caixa' AS title
FROM eventos_manutencao
WHERE sensor_id = $sensor
```

4. Os eventos aparecerão como linhas verticais no gráfico

---

### Dica 3: Alertas no Grafana

O Grafana pode enviar alertas quando valores ultrapassam thresholds:

1. No painel, vá em **Alert** → **Create alert**
2. Configure:

```
Condition: WHEN last() OF query(A, 5m, now) IS BELOW 20
Evaluator: IS BELOW 20
For: 5m
```

3. Configure notificação (e-mail, Slack, etc.)

**Nota:** Para alertas mais robustos, use o sistema de alertas do concentrador ESP32 (OneSignal/Telegram).

---

### Dica 4: Exportar/Importar Dashboard

Para backup ou compartilhar:

**Exportar:**
1. Vá em **Dashboard settings**
2. **JSON Model** → **Copy to Clipboard**
3. Salve em um arquivo `.json`

**Importar:**
1. **Dashboards** → **Import**
2. Cole o JSON ou faça upload do arquivo

---

### Dica 5: Temas Escuro/Claro

Para mudar o tema:

1. Clique no perfil (canto superior direito)
2. **Preferences**
3. **UI Theme:** `Dark` ou `Light`

---

## 📊 Queries SQL Úteis

### Estatísticas do Último Dia

```sql
SELECT 
  sensor_id,
  COUNT(*) AS total_leituras,
  MIN(volume_litros) AS volume_min,
  MAX(volume_litros) AS volume_max,
  AVG(volume_litros) AS volume_medio,
  AVG(percentual) AS percentual_medio
FROM leituras
WHERE timestamp > strftime('%s', 'now', '-1 day')
GROUP BY sensor_id;
```

### Consumo Estimado (Diferença entre Leituras)

```sql
SELECT 
  datetime(timestamp, 'unixepoch', 'localtime') AS data_hora,
  volume_litros,
  LAG(volume_litros) OVER (ORDER BY timestamp) AS volume_anterior,
  volume_litros - LAG(volume_litros) OVER (ORDER BY timestamp) AS consumo
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp DESC
LIMIT 50;
```

### Leituras com Bateria Baixa

```sql
SELECT 
  datetime(timestamp, 'unixepoch', 'localtime') AS data_hora,
  sensor_id,
  tensao_bateria_v,
  volume_litros
FROM leituras
WHERE tensao_bateria_v < 3.3
ORDER BY timestamp DESC
LIMIT 20;
```

### Tempo em Cada Status

```sql
SELECT 
  status,
  COUNT(*) AS quantidade,
  ROUND(COUNT(*) * 100.0 / (SELECT COUNT(*) FROM leituras WHERE sensor_id = 1), 2) AS percentual
FROM leituras
WHERE sensor_id = 1
GROUP BY status
ORDER BY quantidade DESC;
```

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
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns