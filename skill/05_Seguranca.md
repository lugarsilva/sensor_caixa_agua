# Boas Práticas de Segurança do Sistema

## 🎯 Visão Geral

Este documento detalha todas as práticas de segurança implementadas no sistema de monitoramento de caixa d'água, desde a proteção de credenciais até a segurança física dos dispositivos. A segurança em IoT é multicamada e deve ser tratada em todos os níveis do sistema.

---

## 🔐 Camadas de Segurança

O sistema implementa segurança em 5 camadas principais:

```
┌─────────────────────────────────────────────────┐
│  1. PROTEÇÃO DE CREDENCIAIS                     │
│     (secrets.h, .gitignore, NVS)                │
├─────────────────────────────────────────────────┤
│  2. SEGURANÇA NA COMUNICAÇÃO                    │
│     (TLS, MQTT, criptografia)                   │
├─────────────────────────────────────────────────┤
│  3. SEGURANÇA DO RASPBERRY PI                   │
│     (SSH, firewall, atualizações)               │
├─────────────────────────────────────────────────┤
│  4. SEGURANÇA DO GRAFANA                        │
│     (autenticação, acesso remoto)               │
├─────────────────────────────────────────────────┤
│  5. SEGURANÇA DO ESP32                          │
│     (watchdog, deep sleep, validações)          │
└─────────────────────────────────────────────────┘
```

---

## 🛡️ Camada 1: Proteção de Credenciais

### Princípio Fundamental

**NUNCA** coloque credenciais diretamente no código-fonte. Sempre use arquivos separados que não vão para o repositório público.

### ❌ O Que NÃO Fazer

```cpp
// ❌ ERRADO - Credenciais hardcoded
const char* WIFI_SSID = "minha_rede";
const char* WIFI_PASSWORD = "senha123";
const char* MQTT_USER = "admin";
const char* MQTT_PASSWORD = "admin123";
const char* TELEGRAM_BOT_TOKEN = "123456:ABC-DEF...";
```

**Problemas:**
- Credenciais expostas no GitHub
- Qualquer pessoa com acesso ao código vê suas senhas
- Histórico do Git mantém as credenciais mesmo após remoção
- Risco de uso indevido (bots, invasores, etc.)

### ✅ O Que Fazer

#### 1. Criar arquivo `secrets.h` separado

```cpp
// secrets.h (NÃO vai para o GitHub!)
#ifndef SECRETS_H
#define SECRETS_H

// ============================================================
//  WI-FI
// ============================================================
const char* WIFI_SSID     = "sua_rede_wifi";
const char* WIFI_PASSWORD = "sua_senha_wifi";

// ============================================================
//  MQTT (HiveMQ Cloud)
// ============================================================
const char* MQTT_HOST     = "seu-cluster.hivemq.com";
const int   MQTT_PORT     = 8883;
const char* MQTT_USER     = "seu_usuario";
const char* MQTT_PASSWORD = "sua_senha_mqtt";

// ============================================================
//  TELEGRAM (se aplicável)
// ============================================================
const char* TELEGRAM_BOT_TOKEN = "seu_token_bot";
const char* TELEGRAM_CHAT_ID   = "seu_chat_id";

// ============================================================
//  ONESIGNAL (se aplicável)
// ============================================================
const char* ONESIGNAL_APP_ID       = "seu_app_id";
const char* ONESIGNAL_REST_API_KEY = "sua_rest_api_key";

#endif // SECRETS_H
```

#### 2. Criar template público `secrets.example.h`

```cpp
// secrets.example.h (PODE ir para o GitHub)
// Copie este arquivo para "secrets.h" e preencha com seus dados
#ifndef SECRETS_H
#define SECRETS_H

const char* WIFI_SSID     = "SEU_SSID_AQUI";
const char* WIFI_PASSWORD = "SUA_SENHA_WIFI_AQUI";

const char* MQTT_HOST     = "seu-cluster.hivemq.com";
const int   MQTT_PORT     = 8883;
const char* MQTT_USER     = "SEU_USUARIO";
const char* MQTT_PASSWORD = "SUA_SENHA_MQTT";

const char* TELEGRAM_BOT_TOKEN = "SEU_TOKEN_BOT";
const char* TELEGRAM_CHAT_ID   = "SEU_CHAT_ID";

#endif // SECRETS_H
```

#### 3. Configurar `.gitignore`

```gitignore
# ============================================================
# CREDENCIAIS E ARQUIVOS SENSÍVEIS
# ============================================================
secrets.h
*.secret
*.key
*.pem
config.h

# ============================================================
# ARQUIVOS DE BUILD
# ============================================================
build/
*.hex
*.bin
*.elf
*.map

# ============================================================
# ARQUIVOS TEMPORÁRIOS
# ============================================================
*.tmp
*.bak
*.log
*~

# ============================================================
# CONFIGURAÇÕES DO ARDUINO IDE
# ============================================================
preferences.txt

# ============================================================
# CONFIGURAÇÕES DO PLATFORMIO
# ============================================================
platformio.ini
.pio/

# ============================================================
# SISTEMAS OPERACIONAIS
# ============================================================
.DS_Store
Thumbs.db
desktop.ini
```

#### 4. Incluir no código principal

```cpp
// No arquivo .ino principal
#include "secrets.h"  // ← Importa as credenciais

void setup() {
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);
  mqttClient.connect(MQTT_CLIENT_ID, MQTT_USER, MQTT_PASSWORD);
}
```

### Estrutura de Pastas Recomendada

```
projeto_caixa_agua/
├── sensor/
│   └── sensor_v1/
│       ├── sensor_v1.ino
│       ├── secrets.h              ← ⚠️ NÃO vai para o GitHub
│       └── secrets.example.h      ← ✅ Template público
├── concentrador/
│   └── concentrador_v1/
│       ├── concentrador_v1.ino
│       ├── secrets.h              ← ⚠️ NÃO vai para o GitHub
│       └── secrets.example.h      ← ✅ Template público
├── backend/
│   ├── mqtt_listener.py
│   ├── boot_notifier.py
│   └── config.env                 ← ⚠️ NÃO vai para o GitHub
├── .gitignore                     ← ⚠️ CRUCIAL
└── README.md
```

### Verificação Antes do Commit

```bash
# Verificar se secrets.h está sendo ignorado
git status
# Deve mostrar "nothing to commit" ou não listar secrets.h

# Buscar por possíveis secrets no código
grep -r "senha" . --include="*.ino" --include="*.h" --include="*.py"
grep -r "password" . --include="*.ino" --include="*.h" --include="*.py"
grep -r "token" . --include="*.ino" --include="*.h" --include="*.py"

# Verificar arquivo .gitignore
cat .gitignore
```

### Se Credenciais Foram Expostas Acidentalmente

**Ação imediata:**

1. **TROQUE TODAS AS CREDENCIAIS IMEDIATAMENTE:**
   - Senha do Wi-Fi
   - Senha do broker MQTT
   - Token do Telegram Bot (via @BotFather → `/revoke`)
   - API Key do OneSignal
   - Senha do Grafana

2. **Limpar histórico do Git:**

```bash
# Usando BFG Repo-Cleaner (recomendado)
# Baixar em: https://rtyley.github.io/bfg-repo-cleaner/
java -jar bfg.jar --delete-files secrets.h meu-repositorio.git

cd meu-repositorio.git
git reflog expire --expire=now --all
git gc --prune=now
git push --force
```

3. **Contatar o suporte do GitHub** para remover caches

4. **Monitorar** por atividades suspeitas nas próximas semanas

---

## 🔒 Camada 2: Segurança na Comunicação

### MQTT over TLS

#### Configuração Correta

```cpp
#include <WiFiClientSecure.h>

WiFiClientSecure wifiClient;
PubSubClient mqttClient(wifiClient);

void setupMQTT() {
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
  mqttClient.setBufferSize(2048);
  
  // ⚠️ setInsecure() ignora verificação de certificado
  // Em produção, use certificado adequado:
  // wifiClient.setCACert(certificate_pem);
  wifiClient.setInsecure();
}
```

#### Configuração Ideal para Produção

```cpp
// Baixar certificado do broker (HiveMQ)
const char* HiveMQ_CA = R"(
-----BEGIN CERTIFICATE-----
[conteúdo do certificado]
-----END CERTIFICATE-----
)";

void setupMQTT() {
  wifiClient.setCACert(HiveMQ_CA);
  mqttClient.setServer(MQTT_HOST, MQTT_PORT);
}
```

#### Boas Práticas MQTT

| Prática | Descrição |
|---|---|
| ✅ Usar TLS (porta 8883) | Criptografa toda a comunicação |
| ✅ Credenciais fortes | Mínimo 12 caracteres, complexas |
| ✅ Client IDs únicos | Evita conflitos entre dispositivos |
| ✅ QoS adequado | 0 para leituras, 1 para configurações |
| ❌ Não usar porta 1883 | Tráfego em texto puro |
| ❌ Não reutilizar senhas | Cada serviço com senha única |

### NRF24L01+ (Comunicação Local)

#### Limitação Importante

O NRF24L01+ **não possui criptografia nativa**. Os dados trafegam em claro no espectro 2.4GHz.

#### Mitigações Implementadas

1. **Canal fixo 76** (evita canais típicos de Wi-Fi)
2. **Endereçamento personalizado** (dificulta interceptação casual)
3. **CRC 16 bits** (detecta corrupção de dados)
4. **AutoAck + retries** (garante entrega)

#### Para Produção (Recomendado)

Implementar criptografia AES-128:

```cpp
#include <AESLib.h>

// Chave secreta compartilhada (16 bytes)
uint8_t key[16] = { /* sua chave secreta */ };

void enviarMensagemCriptografada(rf24_message_t &msg) {
  // Criptografa o payload
  uint8_t buffer[sizeof(msg)];
  memcpy(buffer, &msg, sizeof(msg));
  
  // AES-128 ECB (simplificado)
  for (int i = 0; i < sizeof(buffer); i += 16) {
    aes128_enc_single(key, buffer + i);
  }
  
  radio.write(buffer, sizeof(buffer));
}

void receberMensagemCriptografada(rf24_message_t &msg) {
  uint8_t buffer[sizeof(msg)];
  radio.read(buffer, sizeof(buffer));
  
  // Descriptografa
  for (int i = 0; i < sizeof(buffer); i += 16) {
    aes128_dec_single(key, buffer + i);
  }
  
  memcpy(&msg, buffer, sizeof(msg));
}
```

#### Gerenciamento de Chaves

**Nunca fazer:**
```cpp
// ❌ Chave hardcoded
uint8_t key[16] = {0x01, 0x02, 0x03, ...};
```

**Fazer:**
```cpp
// ✅ Chave derivada de ID único do ESP32
void derivarChave(uint8_t* key) {
  uint64_t chipId = ESP.getEfuseMac();
  for (int i = 0; i < 16; i++) {
    key[i] = (chipId >> (i * 4)) & 0xFF;
    key[i] ^= 0xA5;  // Ofuscação simples
  }
}
```

---

## 🖥️ Camada 3: Segurança do Raspberry Pi

### Configuração Inicial Segura

#### 1. Trocar Senha Padrão

```bash
# Imediatamente após instalar o DietPi
passwd
# Digite nova senha forte (mínimo 12 caracteres)
```

#### 2. Desabilitar Login Root via SSH

```bash
nano /etc/ssh/sshd_config
```

Alterar:
```
PermitRootLogin no
PasswordAuthentication no  # Se usar chaves SSH
```

Reiniciar SSH:
```bash
systemctl restart ssh
```

#### 3. Usar Chaves SSH (Recomendado)

**No seu computador:**
```bash
# Gerar par de chaves
ssh-keygen -t ed25519 -C "seu_email@exemplo.com"

# Copiar chave pública para o Raspberry
ssh-copy-id root@IP_DO_RASPBERRY
```

**No Raspberry Pi:**
```bash
# Editar configuração SSH
nano /etc/ssh/sshd_config
```

Descomentar/alterar:
```
PubkeyAuthentication yes
PasswordAuthentication no
```

```bash
systemctl restart ssh
```

### Firewall (iptables)

#### Configuração Básica

```bash
# Permitir conexões estabelecidas
iptables -A INPUT -m conntrack --ctstate ESTABLISHED,RELATED -j ACCEPT

# Permitir loopback
iptables -A INPUT -i lo -j ACCEPT

# Permitir SSH (porta 22)
iptables -A INPUT -p tcp --dport 22 -j ACCEPT

# Permitir Grafana (porta 3001)
iptables -A INPUT -p tcp --dport 3001 -j ACCEPT

# Permitir HTTP (porta 80, se usar Nginx)
iptables -A INPUT -p tcp --dport 80 -j ACCEPT

# Bloquear tudo o resto
iptables -A INPUT -j DROP

# Salvar regras
apt install iptables-persistent -y
netfilter-persistent save
```

#### Proteção contra Força Bruta (fail2ban)

```bash
apt install fail2ban -y

# Configurar
nano /etc/fail2ban/jail.local
```

```ini
[sshd]
enabled = true
port = ssh
filter = sshd
logpath = /var/log/auth.log
maxretry = 5
bantime = 3600
findtime = 600
```

```bash
systemctl enable fail2ban
systemctl start fail2ban
```

### Atualizações de Segurança

#### Atualização Manual Periódica

```bash
# Semanalmente
apt update
apt upgrade -y
dietpi-update
```

#### Atualização Automática (Opcional)

```bash
apt install unattended-upgrades -y

# Configurar
dpkg-reconfigure -plow unattended-upgrades
# Selecionar "Yes" para atualizações automáticas
```

### Monitoramento de Processos

```bash
# Ver processos rodando
ps aux

# Ver portas abertas
ss -tlnp

# Ver conexões ativas
ss -tunap

# Ver logs de autenticação
tail -f /var/log/auth.log
```

---

## 📊 Camada 4: Segurança do Grafana

### Senha Forte do Admin

#### Reset de Senha

```bash
# Método 1: grafana-cli
grafana-cli --homepath /usr/share/grafana admin reset-admin-password NovaSenhaForte123!

# Método 2: SQLite direto
apt install apache2-utils -y
HASH=$(htpasswd -nbBC 10 "" "NovaSenhaForte123!" | tr -d ':\n' | cut -c 2-)
sqlite3 /var/lib/grafana/grafana.db "UPDATE user SET password = '$HASH' WHERE login = 'admin';"
systemctl restart grafana-server
```

#### Critérios de Senha Forte

- ✅ Mínimo 12 caracteres
- ✅ Letras maiúsculas e minúsculas
- ✅ Números
- ✅ Caracteres especiais (!@#$%^&*)
- ❌ Não usar informações pessoais
- ❌ Não reutilizar senhas de outros serviços

### Acesso Remoto Seguro

#### Opção 1: DuckDNS + Port Forwarding (Simples)

```bash
# Configurar DuckDNS (via dietpi-software)
dietpi-software
# Marcar: DuckDNS (ID 102)

# Configurar no roteador:
# - Porta externa: 3001
# - Porta interna: 3001
# - IP: IP do Raspberry
# - Protocolo: TCP
```

#### Opção 2: Cloudflare Tunnel (Mais Seguro)

**Vantagens:**
- ✅ Não precisa abrir portas no roteador
- ✅ Criptografia ponta a ponta
- ✅ Proteção contra DDoS
- ✅ Domínio personalizado

**Desvantagens:**
- ⚠️ Configuração mais complexa
- ⚠️ Depende do serviço Cloudflare

### Configurações Recomendadas no Grafana

```ini
# /etc/grafana/grafana.ini

[server]
http_addr = 0.0.0.0
http_port = 3001

[security]
admin_user = admin
# admin_password definido via reset
disable_gravatar = true
cookie_secure = true
cookie_samesite = lax

[users]
allow_sign_up = false
allow_org_create = false
auto_assign_org = true
auto_assign_org_role = Viewer

[auth.anonymous]
enabled = false

[auth.basic]
enabled = true

[session]
provider = file
```

### Autenticação de Dois Fatores (2FA)

O Grafana suporta 2FA via TOTP (Google Authenticator):

1. Login como admin
2. Ir em **Profile** → **Security**
3. Ativar **Two-factor authentication**
4. Escanear QR code com app autenticador
5. Salvar códigos de recuperação

---

## 🔌 Camada 5: Segurança do ESP32

### Watchdog Timer

```cpp
// Habilitar watchdog para reiniciar em caso de travamento
#include <esp_task_wdt.h>

void setup() {
  // Configura watchdog de 10 segundos
  esp_task_wdt_init(10, true);
  esp_task_wdt_add(NULL);
}

void loop() {
  // Reset do watchdog no loop principal
  esp_task_wdt_reset();
  
  // Lógica principal...
  
  delay(100);
}
```

### Validações de Entrada

```cpp
// Sempre validar dados recebidos
void processarMensagem(rf24_message_t &msg) {
  // Validar sensorId
  if (msg.sensorId == 0 || msg.sensorId > NUM_SENSORES_ESPERADOS) {
    Serial.println("[ERRO] sensorId invalido");
    return;
  }
  
  // Validar distância
  if (msg.dados.distanciaCm < 0 || msg.dados.distanciaCm > 500) {
    Serial.println("[ERRO] distancia fora do range");
    return;
  }
  
  // Validar bateria
  if (msg.dados.tensaoBateria < 0 || msg.dados.tensaoBateria > 5.0) {
    Serial.println("[ERRO] tensao bateria invalida");
    return;
  }
  
  // Processar dados válidos...
}
```

### Deep Sleep Seguro

```cpp
void entrarDeepSleep(uint32_t segundos) {
  // Desligar periféricos para economizar energia
  radio.powerDown();
  WiFi.disconnect(true);
  WiFi.mode(WIFI_OFF);
  
  // Configurar wakeup
  esp_sleep_enable_timer_wakeup(segundos * 1000000ULL);
  
  // Entrar em deep sleep
  esp_deep_sleep_start();
}
```

### Proteção contra Leitura Excessiva

```cpp
// Limitar frequência de leituras
unsigned long ultimaLeitura = 0;
const unsigned long MIN_INTERVALO_MS = 5000;  // Mínimo 5 segundos

void loop() {
  unsigned long agora = millis();
  
  if (agora - ultimaLeitura < MIN_INTERVALO_MS) {
    delay(100);
    return;
  }
  
  ultimaLeitura = agora;
  
  // Fazer leitura...
}
```

---

## 💾 Backup e Recuperação

### Backup do Banco de Dados SQLite

#### Script de Backup Automático

```bash
#!/bin/bash
# /opt/caixa_agua/backup.sh

BACKUP_DIR="/opt/caixa_agua/backups"
DB_FILE="/opt/caixa_agua/caixa_agua.db"
DATE=$(date +%Y%m%d_%H%M%S)

mkdir -p $BACKUP_DIR

# Backup usando comando nativo do SQLite (evita corrupção)
sqlite3 $DB_FILE ".backup $BACKUP_DIR/caixa_agua_$DATE.db"

# Compactar backup
gzip $BACKUP_DIR/caixa_agua_$DATE.db

# Remover backups com mais de 30 dias
find $BACKUP_DIR -name "caixa_agua_*.db.gz" -mtime +30 -delete

echo "Backup criado: caixa_agua_$DATE.db.gz"
```

#### Agendamento via Cron

```bash
# Editar crontab
crontab -e

# Adicionar linha (backup diário às 3h da manhã)
0 3 * * * /opt/caixa_agua/backup.sh >> /var/log/backup.log 2>&1
```

### Backup das Configurações

```bash
# Backup de serviços systemd
tar -czf systemd_backup_$(date +%Y%m%d).tar.gz \
  /etc/systemd/system/*.service

# Backup de configurações do Grafana
tar -czf grafana_backup_$(date +%Y%m%d).tar.gz \
  /etc/grafana/ \
  /var/lib/grafana/

# Backup de scripts Python
tar -czf scripts_backup_$(date +%Y%m%d).tar.gz \
  /opt/caixa_agua/
```

### Backup Remoto (Recomendado)

```bash
# Enviar backup para nuvem (exemplo com rclone)
apt install rclone -y
rclone config
# Configurar provedor (Google Drive, Dropbox, etc.)

# No script de backup, adicionar:
rclone copy $BACKUP_DIR/caixa_agua_$DATE.db.gz remote:backups/caixa_agua/
```

### Recuperação de Desastre

```bash
# Restaurar banco de dados
gunzip caixa_agua_20260717_030000.db.gz
cp caixa_agua_20260717_030000.db /opt/caixa_agua/caixa_agua.db
chmod 666 /opt/caixa_agua/caixa_agua.db

# Reiniciar serviços
systemctl restart mqtt_listener
systemctl restart grafana-server
```

---

## 📝 Monitoramento e Logs

### Logs do Sistema

```bash
# Ver logs em tempo real
journalctl -f

# Logs de um serviço específico
journalctl -u mqtt_listener.service -f
journalctl -u boot_notifier.service -f
journalctl -u grafana-server.service -f

# Logs desde o último boot
journalctl --boot

# Logs das últimas 24 horas
journalctl --since "24 hours ago"
```

### Logs de Aplicação

```python
# mqtt_listener.py - Configuração de logs
import logging

logging.basicConfig(
    level=logging.INFO,
    format='%(asctime)s - %(levelname)s - %(message)s',
    handlers=[
        logging.FileHandler("/var/log/mqtt_listener.log"),
        logging.StreamHandler()
    ]
)

# Rotacionar logs automaticamente
from logging.handlers import RotatingFileHandler

handler = RotatingFileHandler(
    "/var/log/mqtt_listener.log",
    maxBytes=10*1024*1024,  # 10MB
    backupCount=5
)
```

### Alertas de Monitoramento

#### Script de Verificação de Saúde

```bash
#!/bin/bash
# /opt/caixa_agua/health_check.sh

# Verificar se serviços estão rodando
SERVICES=("mqtt_listener" "grafana-server" "nginx")

for service in "${SERVICES[@]}"; do
  if ! systemctl is-active --quiet $service; then
    echo "ALERTA: $service não está rodando!"
    # Enviar notificação (e-mail, Telegram, etc.)
  fi
done

# Verificar espaço em disco
DISK_USAGE=$(df / | tail -1 | awk '{print $5}' | sed 's/%//')
if [ $DISK_USAGE -gt 80 ]; then
  echo "ALERTA: Disco com $DISK_USAGE% de uso!"
fi

# Verificar temperatura do CPU
TEMP=$(vcgencmd measure_temp | cut -d= -f2 | cut -d' -f1)
if (( $(echo "$TEMP > 70" | bc -l) )); then
  echo "ALERTA: CPU muito quente ($TEMP°C)!"
fi
```

#### Agendamento

```bash
# Verificar a cada 5 minutos
*/5 * * * * /opt/caixa_agua/health_check.sh >> /var/log/health.log 2>&1
```

---

## ✅ Checklist de Segurança

### Antes de Colocar em Produção

- [ ] **Credenciais:**
  - [ ] Arquivo `secrets.h` criado
  - [ ] `.gitignore` configurado
  - [ ] Template `secrets.example.h` criado
  - [ ] Senhas fortes (mínimo 12 caracteres)
  - [ ] Senhas únicas para cada serviço
  - [ ] Credenciais não estão no histórico do Git

- [ ] **Raspberry Pi:**
  - [ ] Senha padrão trocada
  - [ ] SSH com chaves (opcional mas recomendado)
  - [ ] Firewall configurado
  - [ ] fail2ban instalado
  - [ ] Atualizações automáticas configuradas
  - [ ] Backup automático do banco de dados

- [ ] **Grafana:**
  - [ ] Senha do admin forte
  - [ ] 2FA ativado (recomendado)
  - [ ] `allow_sign_up = false`
  - [ ] Acesso remoto seguro (DuckDNS + port forwarding)

- [ ] **ESP32:**
  - [ ] Watchdog timer habilitado
  - [ ] Validações de entrada implementadas
  - [ ] Deep sleep configurado corretamente
  - [ ] Credenciais em `secrets.h`

- [ ] **Comunicação:**
  - [ ] MQTT usando TLS (porta 8883)
  - [ ] NRF24L01+ em canal fixo (76)
  - [ ] Criptografia considerada para produção

- [ ] **Monitoramento:**
  - [ ] Logs configurados
  - [ ] Alertas de saúde implementados
  - [ ] Backup remoto configurado

### Auditoria Periódica (Mensal)

- [ ] Verificar logs de autenticação
- [ ] Revisar conexões ativas
- [ ] Atualizar sistema e bibliotecas
- [ ] Testar backups (restauração)
- [ ] Revisar permissões de arquivos
- [ ] Verificar espaço em disco

---

## 🚨 Resposta a Incidentes

### Se Suspeitar de Invasão

1. **Isolar o dispositivo:**
   ```bash
   # Desconectar da internet imediatamente
   ip link set wlan0 down
   ```

2. **Coletar evidências:**
   ```bash
   # Salvar logs
   journalctl --since "24 hours ago" > /tmp/logs_suspeitos.txt
   
   # Listar processos
   ps auxf > /tmp/processos.txt
   
   # Listar conexões
   ss -tunap > /tmp/conexoes.txt
   ```

3. **Trocar todas as credenciais:**
   - Senha do Wi-Fi
   - Senha do MQTT
   - Token do Telegram
   - API Keys
   - Senha do Grafana

4. **Analisar e remediar:**
   - Identificar vetor de ataque
   - Corrigir vulnerabilidade
   - Restaurar de backup limpo (se necessário)

5. **Documentar o incidente:**
   - Data/hora da detecção
   - Vetor de ataque
   - Dados comprometidos
   - Ações tomadas
   - Lições aprendidas

### Contatos Úteis

- **HiveMQ Cloud:** suporte@hivemq.com
- **GitHub Security:** https://github.com/contact/report-abuse
- **Telegram Bot Support:** @BotFather

---

## 📚 Recursos Adicionais

### Leituras Recomendadas

- [OWASP IoT Top 10](https://owasp.org/www-project-internet-of-things/)
- [MQTT Security Best Practices](https://www.hivemq.com/blog/mqtt-security-fundamentals/)
- [Raspberry Pi Security](https://www.raspberrypi.org/documentation/configuration/security.md)
- [ESP32 Security Guide](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/security/security-features-enable.html)

### Ferramentas Úteis

- **nmap:** Scanner de portas e redes
- **Wireshark:** Análise de tráfego de rede
- **fail2ban:** Proteção contra força bruta
- **rclone:** Backup para nuvem
- **Let's Encrypt:** Certificados SSL gratuitos

---

## 📚 Arquivos Relacionados

- [01_Arquitetura.md](01_Arquitetura.md) - Visão geral do sistema
- [02_Hardware.md](02_Hardware.md) - Hardwares e pinagem
- [03_Protocolos.md](03_Protocolos.md) - Protocolos de comunicação
- [04_Calculos.md](04_Calculos.md) - Fórmulas geométricas
- [06_Sensor_Code.md](06_Sensor_Code.md) - Código fonte do sensor
- [07_Concentrador_Code.md](07_Concentrador_Code.md) - Código fonte do concentrador
- [08_Backend_Code.md](08_Backend_Code.md) - Scripts Python
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns