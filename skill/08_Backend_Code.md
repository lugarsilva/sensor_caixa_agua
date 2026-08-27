# Scripts Python do Backend (Raspberry Pi)

## 🎯 Visão Geral

Este documento contém todos os scripts Python e configurações do backend executado no Raspberry Pi, responsável por:

- Escutar mensagens MQTT do concentrador
- Persistir dados no banco SQLite
- Notificar quando o Raspberry Pi inicia (boot)
- Gerenciar serviços systemd para execução automática
- Manter logs detalhados para troubleshooting

---

## 📁 Estrutura de Arquivos

```
/opt/caixa_agua/
├── mqtt_listener.py           ← Escuta MQTT e salva no SQLite
├── boot_notifier.py           ← Notifica boot do Raspberry
├── test_mqtt.py               ← Script de teste (opcional)
├── caixa_agua.db              ← Banco de dados SQLite
├── backups/                   ← Pasta de backups automáticos
│   └── caixa_agua_YYYYMMDD.db.gz
└── queue.jsonl                ← (não usado, apenas referência)

/etc/systemd/system/
├── mqtt_listener.service      ← Serviço do listener MQTT
└── boot_notifier.service      ← Serviço do boot notifier

/var/log/
├── mqtt_listener.log          ← Log do listener
└── boot_notifier.log          ← Log do boot notifier
```

---

## 🛠️ Instalação de Dependências

### Via apt (Recomendado no DietPi/Debian)

```bash
# Atualizar sistema
apt update && apt upgrade -y

# Instalar dependências Python
apt install python3-paho-mqtt -y
apt install python3-requests -y

# Instalar SQLite (geralmente já vem instalado)
apt install sqlite3 -y

# Verificar instalação
python3 -c "import paho.mqtt.client as mqtt; print('paho-mqtt OK')"
python3 -c "import sqlite3; print('sqlite3 OK')"
```

### Alternativa com pip (se necessário)

```bash
pip3 install paho-mqtt requests --break-system-packages
```

---

## 📄 Script 1: mqtt_listener.py

### Função

Escuta continuamente o tópico MQTT `casa/caixa_agua/leitura/+` e salva cada mensagem recebida no banco de dados SQLite.

### Código Completo

```python
#!/usr/bin/env python3
"""
============================================================
  MQTT LISTENER - Backend do Sistema de Monitoramento
  Escuta mensagens MQTT do concentrador e salva no SQLite.
  
  Executado como serviço systemd (mqtt_listener.service)
  Roda continuamente com reconexão automática.
============================================================
"""

import paho.mqtt.client as mqtt
import sqlite3
import json
import time
import logging
import sys
from logging.handlers import RotatingFileHandler

# ============================================================
# CONFIGURAÇÕES MQTT
# ============================================================
MQTT_HOST = "seu-cluster.hivemq.com"
MQTT_PORT = 8883
MQTT_USER = "seu_usuario_mqtt"
MQTT_PASSWORD = "sua_senha_mqtt"
MQTT_CLIENT_ID = "raspberry_listener"
MQTT_TOPIC = "casa/caixa_agua/leitura/+"

# ============================================================
# CONFIGURAÇÕES DO BANCO DE DADOS
# ============================================================
DB_PATH = "/opt/caixa_agua/caixa_agua.db"

# ============================================================
# CONFIGURAÇÃO DE LOGS
# ============================================================
LOG_FILE = "/var/log/mqtt_listener.log"

# Handler para arquivo com rotação (10MB, 5 backups)
file_handler = RotatingFileHandler(
    LOG_FILE,
    maxBytes=10*1024*1024,
    backupCount=5
)
file_handler.setFormatter(logging.Formatter(
    '%(asctime)s - %(levelname)s - %(message)s'
))

# Handler para console
console_handler = logging.StreamHandler(sys.stdout)
console_handler.setFormatter(logging.Formatter(
    '%(asctime)s - %(levelname)s - %(message)s'
))

# Configuração do logger
logger = logging.getLogger(__name__)
logger.setLevel(logging.INFO)
logger.addHandler(file_handler)
logger.addHandler(console_handler)

# ============================================================
# FUNÇÕES DO BANCO DE DADOS
# ============================================================
def init_db():
    """Inicializa o banco de dados com a estrutura necessária"""
    try:
        conn = sqlite3.connect(DB_PATH)
        cursor = conn.cursor()
        
        # Cria tabela principal de leituras
        cursor.execute("""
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
            )
        """)
        
        # Cria tabela de eventos de boot
        cursor.execute("""
            CREATE TABLE IF NOT EXISTS boot_events (
                id INTEGER PRIMARY KEY AUTOINCREMENT,
                timestamp INTEGER NOT NULL,
                hostname TEXT,
                ip_local TEXT,
                ip_publico TEXT,
                uptime TEXT,
                sistema TEXT,
                status TEXT,
                mensagem TEXT,
                recebido_em DATETIME DEFAULT CURRENT_TIMESTAMP
            )
        """)
        
        # Cria índices para otimizar queries do Grafana
        cursor.execute("""
            CREATE INDEX IF NOT EXISTS idx_leituras_sensor_tempo 
            ON leituras(sensor_id, timestamp)
        """)
        
        cursor.execute("""
            CREATE INDEX IF NOT EXISTS idx_leituras_status 
            ON leituras(status)
        """)
        
        cursor.execute("""
            CREATE INDEX IF NOT EXISTS idx_boot_timestamp 
            ON boot_events(timestamp)
        """)
        
        conn.commit()
        conn.close()
        
        logger.info("✅ Banco de dados inicializado com sucesso")
        return True
        
    except Exception as e:
        logger.error(f"❌ Erro ao inicializar banco: {e}")
        return False

def salvar_leitura(payload):
    """Salva uma leitura no banco de dados"""
    try:
        conn = sqlite3.connect(DB_PATH)
        cursor = conn.cursor()
        
        cursor.execute("""
            INSERT INTO leituras 
            (timestamp, sensor_id, distancia_cm, volume_litros, 
             percentual, status, tensao_bateria_v)
            VALUES (?, ?, ?, ?, ?, ?, ?)
        """, (
            payload.get('timestamp'),
            payload.get('sensor_id'),
            payload.get('distancia_cm'),
            payload.get('volume_litros'),
            payload.get('percentual'),
            payload.get('status'),
            payload.get('tensao_bateria_v')
        ))
        
        conn.commit()
        conn.close()
        return True
        
    except Exception as e:
        logger.error(f"❌ Erro ao salvar leitura: {e}")
        return False

def salvar_boot_event(payload):
    """Salva um evento de boot no banco de dados"""
    try:
        conn = sqlite3.connect(DB_PATH)
        cursor = conn.cursor()
        
        cursor.execute("""
            INSERT INTO boot_events 
            (timestamp, hostname, ip_local, ip_publico, 
             uptime, sistema, status, mensagem)
            VALUES (?, ?, ?, ?, ?, ?, ?, ?)
        """, (
            payload.get('timestamp'),
            payload.get('hostname'),
            payload.get('ip_local'),
            payload.get('ip_publico'),
            payload.get('uptime'),
            payload.get('sistema'),
            payload.get('status'),
            payload.get('mensagem')
        ))
        
        conn.commit()
        conn.close()
        return True
        
    except Exception as e:
        logger.error(f"❌ Erro ao salvar boot event: {e}")
        return False

# ============================================================
# CALLBACKS MQTT
# ============================================================
def on_connect(client, userdata, flags, rc):
    """Callback executado quando conecta ao broker"""
    if rc == 0:
        logger.info("✅ Conectado ao broker MQTT com sucesso!")
        client.subscribe(MQTT_TOPIC)
        logger.info(f"📡 Inscrito no tópico: {MQTT_TOPIC}")
        
        # Também se inscreve no tópico de boot do Raspberry
        client.subscribe("casa/raspberry/status")
        logger.info("📡 Inscrito em: casa/raspberry/status")
    else:
        logger.error(f"❌ Falha na conexão MQTT. Código: {rc}")

def on_disconnect(client, userdata, rc):
    """Callback executado quando desconecta"""
    if rc != 0:
        logger.warning(f"⚠️ Desconexão inesperada (rc={rc}). Reconectando...")
    else:
        logger.info("🔌 Desconectado do broker MQTT")

def on_message(client, userdata, msg):
    """Callback executado quando recebe uma mensagem"""
    try:
        # Decodifica a mensagem JSON
        payload = json.loads(msg.payload.decode('utf-8'))
        topic = msg.topic
        
        # Roteia baseado no tópico
        if topic.startswith("casa/caixa_agua/leitura/"):
            # É uma leitura de sensor
            sensor_id = payload.get('sensor_id', '?')
            volume = payload.get('volume_litros', 0)
            percentual = payload.get('percentual', 0)
            status = payload.get('status', '?')
            
            if salvar_leitura(payload):
                logger.info(
                    f"💾 Sensor {sensor_id} | {volume:.1f}L "
                    f"({percentual:.1f}%) | Status: {status}"
                )
            else:
                logger.error("❌ Falha ao salvar leitura no banco")
                
        elif topic == "casa/raspberry/status":
            # É um evento de boot
            hostname = payload.get('hostname', '?')
            ip_local = payload.get('ip_local', '?')
            
            if salvar_boot_event(payload):
                logger.info(
                    f"🍓 Boot registrado: {hostname} | "
                    f"IP: {ip_local}"
                )
            else:
                logger.error("❌ Falha ao salvar boot event")
                
        else:
            logger.warning(f"⚠️ Tópico desconhecido: {topic}")
            
    except json.JSONDecodeError as e:
        logger.error(f"❌ Erro ao decodificar JSON: {e}")
        logger.error(f"   Payload: {msg.payload}")
    except Exception as e:
        logger.error(f"❌ Erro inesperado: {e}")
        import traceback
        logger.error(traceback.format_exc())

# ============================================================
# FUNÇÃO PRINCIPAL
# ============================================================
def main():
    """Função principal do listener"""
    logger.info("=" * 60)
    logger.info("🚀 MQTT LISTENER INICIANDO")
    logger.info("=" * 60)
    
    # Inicializa o banco de dados
    if not init_db():
        logger.error("❌ Falha ao inicializar banco. Saindo.")
        sys.exit(1)
    
    # Configura o cliente MQTT
    client = mqtt.Client(client_id=MQTT_CLIENT_ID)
    client.username_pw_set(MQTT_USER, MQTT_PASSWORD)
    client.tls_set()  # TLS para HiveMQ Cloud
    
    # Define callbacks
    client.on_connect = on_connect
    client.on_disconnect = on_disconnect
    client.on_message = on_message
    
    # Loop principal com reconexão automática
    while True:
        try:
            logger.info(f"📡 Conectando ao broker: {MQTT_HOST}:{MQTT_PORT}")
            client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
            client.loop_forever()
        except KeyboardInterrupt:
            logger.info("🛑 Interrupção manual. Encerrando...")
            break
        except Exception as e:
            logger.error(f"⚠️ Erro de conexão: {e}")
            logger.info("🔄 Tentando reconectar em 5 segundos...")
            time.sleep(5)
    
    logger.info("👋 MQTT Listener encerrado")

if __name__ == "__main__":
    main()
```

### Permissões

```bash
chmod +x /opt/caixa_agua/mqtt_listener.py
```

### Teste Manual

```bash
# Executar manualmente para testar
python3 -u /opt/caixa_agua/mqtt_listener.py

# Deve aparecer:
# 2026-07-17 23:00:00 - INFO - ============================================================
# 2026-07-17 23:00:00 - INFO - 🚀 MQTT LISTENER INICIANDO
# 2026-07-17 23:00:00 - INFO - ============================================================
# 2026-07-17 23:00:00 - INFO - ✅ Banco de dados inicializado com sucesso
# 2026-07-17 23:00:00 - INFO - 📡 Conectando ao broker: seu-cluster.hivemq.com:8883
# 2026-07-17 23:00:01 - INFO - ✅ Conectado ao broker MQTT com sucesso!
# 2026-07-17 23:00:01 - INFO - 📡 Inscrito no tópico: casa/caixa_agua/leitura/+
# 2026-07-17 23:00:01 - INFO - 📡 Inscrito em: casa/raspberry/status

# Pressione Ctrl+C para parar
```

---

## 📄 Script 2: boot_notifier.py

### Função

Executado no boot do Raspberry Pi, coleta informações do sistema (hostname, IP local, IP público, uptime) e publica no tópico MQTT `casa/raspberry/status`.

### Código Completo

```python
#!/usr/bin/env python3
"""
============================================================
  BOOT NOTIFIER - Raspberry Pi
  Envia uma mensagem MQTT informando que o Raspberry iniciou,
  com IP local, IP público e informações do sistema.
  
  Executado como serviço systemd (boot_notifier.service)
  Roda apenas uma vez no boot e termina.
  
  Usa apenas bibliotecas nativas do Python + paho-mqtt.
============================================================
"""

import socket
import platform
import time
import json
import sys
import urllib.request
import paho.mqtt.client as mqtt

# ============================================================
# CONFIGURAÇÕES MQTT
# ============================================================
MQTT_HOST = "seu-cluster.hivemq.com"
MQTT_PORT = 8883
MQTT_USER = "seu_usuario_mqtt"
MQTT_PASSWORD = "sua_senha_mqtt"
MQTT_CLIENT_ID = "raspberry_boot_notifier"
MQTT_TOPIC = "casa/raspberry/status"

# ============================================================
# FUNÇÕES AUXILIARES
# ============================================================
def get_ip_local():
    """Pega o IP local de forma simples e robusta"""
    try:
        s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        try:
            # Conecta a um servidor público (não envia dados)
            # Apenas descobre qual interface seria usada
            s.connect(("8.8.8.8", 80))
            ip = s.getsockname()[0]
            s.close()
            return ip
        except Exception:
            s.close()
            return "desconhecido"
    except Exception as e:
        print(f"⚠️ Erro ao pegar IP local: {e}", flush=True)
        return "desconhecido"

def get_ip_publico():
    """Pega o IP público via API externa"""
    try:
        req = urllib.request.Request(
            "https://api.ipify.org?format=json",
            headers={'User-Agent': 'Mozilla/5.0'}
        )
        with urllib.request.urlopen(req, timeout=5) as response:
            data = json.loads(response.read().decode('utf-8'))
            return data.get("ip", "desconhecido")
    except Exception as e:
        print(f"⚠️ Erro ao pegar IP público: {e}", flush=True)
        return "desconhecido"

def get_hostname():
    """Retorna o hostname do Raspberry"""
    try:
        return socket.gethostname()
    except Exception:
        return "desconhecido"

def get_uptime():
    """Retorna o uptime formatado"""
    try:
        with open('/proc/uptime', 'r') as f:
            uptime_seconds = float(f.readline().split()[0])
            hours = int(uptime_seconds // 3600)
            minutes = int((uptime_seconds % 3600) // 60)
            return f"{hours}h {minutes}min"
    except Exception:
        return "desconhecido"

def get_versao_sistema():
    """Retorna informações do sistema"""
    try:
        with open('/etc/os-release', 'r') as f:
            for line in f:
                if line.startswith('PRETTY_NAME='):
                    return line.split('=')[1].strip().strip('"')
    except Exception:
        return platform.platform()

# ============================================================
# FUNÇÃO PRINCIPAL
# ============================================================
def main():
    print("=" * 60, flush=True)
    print("🚀 BOOT NOTIFIER INICIANDO", flush=True)
    print("=" * 60, flush=True)
    
    try:
        # Aguarda rede ficar disponível (importante no boot)
        print("📡 Aguardando rede...", flush=True)
        time.sleep(10)
        
        # Coleta informações do sistema
        print("📊 Coletando informações...", flush=True)
        
        hostname = get_hostname()
        print(f"   Hostname: {hostname}", flush=True)
        
        ip_local = get_ip_local()
        print(f"   IP Local: {ip_local}", flush=True)
        
        ip_publico = get_ip_publico()
        print(f"   IP Público: {ip_publico}", flush=True)
        
        uptime = get_uptime()
        print(f"   Uptime: {uptime}", flush=True)
        
        versao_sistema = get_versao_sistema()
        print(f"   Sistema: {versao_sistema}", flush=True)
        
        timestamp = int(time.time())
        
        # Monta o payload JSON
        payload = {
            "timestamp": timestamp,
            "hostname": hostname,
            "ip_local": ip_local,
            "ip_publico": ip_publico,
            "uptime": uptime,
            "sistema": versao_sistema,
            "status": "online",
            "mensagem": f"Raspberry Pi {hostname} iniciou com sucesso!"
        }
        
        json_str = json.dumps(payload, ensure_ascii=False)
        
        # Conecta ao MQTT
        print(f"\n📡 Conectando ao MQTT: {MQTT_HOST}:{MQTT_PORT}", flush=True)
        
        client = mqtt.Client(client_id=MQTT_CLIENT_ID)
        client.username_pw_set(MQTT_USER, MQTT_PASSWORD)
        client.tls_set()
        
        conectado = False
        
        def on_connect(client, userdata, flags, rc):
            nonlocal conectado
            if rc == 0:
                print("✅ Conectado ao broker MQTT!", flush=True)
                # Publica com retain=True (última mensagem fica disponível)
                result = client.publish(MQTT_TOPIC, json_str, retain=True)
                if result.rc == 0:
                    print(f"✅ Mensagem publicada em: {MQTT_TOPIC}", flush=True)
                    print(f"📨 Payload: {json_str}", flush=True)
                else:
                    print(f"❌ Falha ao publicar: rc={result.rc}", flush=True)
                time.sleep(1)
                client.disconnect()
                conectado = True
            else:
                print(f"❌ Falha na conexão MQTT. Código: {rc}", flush=True)
        
        client.on_connect = on_connect
        
        client.connect(MQTT_HOST, MQTT_PORT, keepalive=60)
        client.loop_start()
        
        # Aguarda conexão (timeout 30s)
        timeout = 30
        start = time.time()
        while not conectado and (time.time() - start) < timeout:
            time.sleep(0.5)
        
        client.loop_stop()
        
        if conectado:
            print("\n" + "=" * 60, flush=True)
            print("✅ BOOT NOTIFIER CONCLUÍDO COM SUCESSO", flush=True)
            print("=" * 60, flush=True)
            return 0
        else:
            print("\n❌ Timeout ao conectar ao MQTT", flush=True)
            return 1
            
    except Exception as e:
        print(f"\n❌ Erro inesperado: {e}", flush=True)
        import traceback
        traceback.print_exc()
        return 1

if __name__ == "__main__":
    sys.exit(main())
```

### Permissões

```bash
chmod +x /opt/caixa_agua/boot_notifier.py
```

### Teste Manual

```bash
python3 -u /opt/caixa_agua/boot_notifier.py

# Deve aparecer:
# ============================================================
# 🚀 BOOT NOTIFIER INICIANDO
# ============================================================
# 📡 Aguardando rede...
# 📊 Coletando informações...
#    Hostname: DietPi
#    IP Local: 192.168.1.50
#    IP Público: 203.0.113.45
#    Uptime: 0h 5min
#    Sistema: DietPi GNU/Linux 9 (bookworm)
# 
# 📡 Conectando ao MQTT: seu-cluster.hivemq.com:8883
# ✅ Conectado ao broker MQTT!
# ✅ Mensagem publicada em: casa/raspberry/status
# ============================================================
# ✅ BOOT NOTIFIER CONCLUÍDO COM SUCESSO
# ============================================================
```

---

## 📄 Script 3: test_mqtt.py (Opcional)

### Função

Script simples para testar a conexão MQTT antes de configurar os serviços.

### Código

```python
#!/usr/bin/env python3
"""
Script de teste simples para conexão MQTT
"""

import sys
import time
import paho.mqtt.client as mqtt

print("🚀 Iniciando teste MQTT...", flush=True)

def on_connect(client, userdata, flags, rc):
    print(f"✅ Conectado! rc={rc}", flush=True)
    if rc == 0:
        client.publish("casa/teste", "Hello from Raspberry!", retain=True)
        print("✅ Mensagem publicada!", flush=True)
        time.sleep(1)
        client.disconnect()
    else:
        print(f"❌ Falha na conexão: {rc}", flush=True)

client = mqtt.Client(client_id="teste_simples")
client.username_pw_set("seu_usuario_mqtt", "sua_senha_mqtt")
client.tls_set()
client.on_connect = on_connect

try:
    print("📡 Conectando ao broker...", flush=True)
    client.connect("seu-cluster.hivemq.com", 8883, 60)
    client.loop_start()
    time.sleep(5)
    client.loop_stop()
    print("✅ Teste concluído!", flush=True)
except Exception as e:
    print(f"❌ Erro: {e}", flush=True)
    import traceback
    traceback.print_exc()
```

---

## 🔧 Serviços Systemd

### Serviço 1: mqtt_listener.service

```bash
nano /etc/systemd/system/mqtt_listener.service
```

```ini
[Unit]
Description=MQTT Listener para Caixa D'Agua
Documentation=https://github.com/seu-usuario/caixa-agua-monitor
After=network-online.target
Wants=network-online.target

[Service]
Type=simple
ExecStart=/usr/bin/python3 -u /opt/caixa_agua/mqtt_listener.py
WorkingDirectory=/opt/caixa_agua
Restart=always
RestartSec=10
User=root
StandardOutput=journal
StandardError=journal
SyslogIdentifier=mqtt_listener

# Segurança
NoNewPrivileges=true
ProtectSystem=strict
ProtectHome=true
ReadWritePaths=/opt/caixa_agua /var/log

[Install]
WantedBy=multi-user.target
```

### Serviço 2: boot_notifier.service

```bash
nano /etc/systemd/system/boot_notifier.service
```

```ini
[Unit]
Description=Notifica via MQTT quando o Raspberry Pi inicia
After=network-online.target
Wants=network-online.target

[Service]
Type=oneshot
ExecStart=/usr/bin/python3 -u /opt/caixa_agua/boot_notifier.py
WorkingDirectory=/opt/caixa_agua
RemainAfterExit=yes
User=root
StandardOutput=journal
StandardError=journal
SyslogIdentifier=boot_notifier

[Install]
WantedBy=multi-user.target
```

### Habilitar e Iniciar Serviços

```bash
# Recarrega configurações do systemd
systemctl daemon-reload

# Habilita para iniciar no boot
systemctl enable mqtt_listener.service
systemctl enable boot_notifier.service

# Inicia os serviços
systemctl start mqtt_listener.service
systemctl start boot_notifier.service

# Verifica status
systemctl status mqtt_listener.service
systemctl status boot_notifier.service
```

---

## 🗄️ Estrutura do Banco de Dados

### Tabela: leituras

```sql
CREATE TABLE leituras (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    timestamp INTEGER NOT NULL,           -- Unix timestamp (segundos)
    sensor_id INTEGER NOT NULL,           -- ID do sensor (1-255)
    distancia_cm REAL NOT NULL,           -- Distância medida (cm)
    volume_litros REAL NOT NULL,          -- Volume calculado (L)
    percentual REAL NOT NULL,             -- Percentual (0-100)
    status TEXT NOT NULL,                 -- Status: cheia/normal/baixo/critico
    tensao_bateria_v REAL,                -- Tensão da bateria (V)
    recebido_em DATETIME DEFAULT CURRENT_TIMESTAMP  -- Quando foi recebido
);

-- Índices para otimização
CREATE INDEX idx_leituras_sensor_tempo ON leituras(sensor_id, timestamp);
CREATE INDEX idx_leituras_status ON leituras(status);
```

### Tabela: boot_events

```sql
CREATE TABLE boot_events (
    id INTEGER PRIMARY KEY AUTOINCREMENT,
    timestamp INTEGER NOT NULL,
    hostname TEXT,
    ip_local TEXT,
    ip_publico TEXT,
    uptime TEXT,
    sistema TEXT,
    status TEXT,
    mensagem TEXT,
    recebido_em DATETIME DEFAULT CURRENT_TIMESTAMP
);

CREATE INDEX idx_boot_timestamp ON boot_events(timestamp);
```

### Queries Úteis

```sql
-- Últimas 10 leituras do sensor 1
SELECT 
    datetime(timestamp, 'unixepoch', 'localtime') AS data_hora,
    volume_litros,
    percentual,
    status
FROM leituras
WHERE sensor_id = 1
ORDER BY timestamp DESC
LIMIT 10;

-- Estatísticas do último dia
SELECT 
    sensor_id,
    COUNT(*) AS total_leituras,
    MIN(volume_litros) AS volume_min,
    MAX(volume_litros) AS volume_max,
    AVG(volume_litros) AS volume_medio
FROM leituras
WHERE timestamp > strftime('%s', 'now', '-1 day')
GROUP BY sensor_id;

-- Histórico de boots
SELECT 
    datetime(timestamp, 'unixepoch', 'localtime') AS data_hora,
    hostname,
    ip_local,
    ip_publico,
    uptime
FROM boot_events
ORDER BY timestamp DESC
LIMIT 10;

-- Contagem de leituras por status
SELECT 
    status,
    COUNT(*) AS quantidade
FROM leituras
GROUP BY status
ORDER BY quantidade DESC;
```

---

## 💾 Backup Automático

### Script de Backup

```bash
nano /opt/caixa_agua/backup.sh
```

```bash
#!/bin/bash
# ============================================================
# Script de backup automático do banco de dados
# Executado diariamente via cron
# ============================================================

BACKUP_DIR="/opt/caixa_agua/backups"
DB_FILE="/opt/caixa_agua/caixa_agua.db"
DATE=$(date +%Y%m%d_%H%M%S)
LOG_FILE="/var/log/caixa_agua_backup.log"

# Cria diretório de backups se não existir
mkdir -p $BACKUP_DIR

# Função de log
log() {
    echo "$(date '+%Y-%m-%d %H:%M:%S') - $1" | tee -a $LOG_FILE
}

log "Iniciando backup..."

# Backup usando comando nativo do SQLite (evita corrupção)
if sqlite3 $DB_FILE ".backup '$BACKUP_DIR/caixa_agua_$DATE.db'"; then
    log "✅ Backup criado: caixa_agua_$DATE.db"
    
    # Compactar backup
    if gzip "$BACKUP_DIR/caixa_agua_$DATE.db"; then
        log "✅ Backup compactado: caixa_agua_$DATE.db.gz"
    else
        log "⚠️ Falha ao compactar backup"
    fi
else
    log "❌ Falha ao criar backup"
    exit 1
fi

# Remover backups com mais de 30 dias
DELETED=$(find $BACKUP_DIR -name "caixa_agua_*.db.gz" -mtime +30 -delete -print | wc -l)
log "🗑️ Removidos $DELETED backups antigos (>30 dias)"

# Mostrar espaço em disco
DISK_USAGE=$(df -h $BACKUP_DIR | tail -1 | awk '{print $5}')
log "💾 Uso do disco: $DISK_USAGE"

log "Backup concluído com sucesso"
```

```bash
chmod +x /opt/caixa_agua/backup.sh
```

### Agendamento via Cron

```bash
# Editar crontab
crontab -e

# Adicionar linha (backup diário às 3h da manhã)
0 3 * * * /opt/caixa_agua/backup.sh
```

### Teste Manual

```bash
/opt/caixa_agua/backup.sh
```

---

## 📊 Monitoramento e Logs

### Ver Logs em Tempo Real

```bash
# Logs do listener MQTT
journalctl -u mqtt_listener.service -f

# Logs do boot notifier
journalctl -u boot_notifier.service -f

# Logs do backup
tail -f /var/log/caixa_agua_backup.log

# Logs da aplicação (arquivo)
tail -f /var/log/mqtt_listener.log
```

### Ver Logs Históricos

```bash
# Últimas 50 linhas do listener
journalctl -u mqtt_listener.service -n 50 --no-pager

# Logs das últimas 24 horas
journalctl -u mqtt_listener.service --since "24 hours ago"

# Logs desde o último boot
journalctl -u mqtt_listener.service --boot
```

### Status dos Serviços

```bash
# Status de todos os serviços do projeto
systemctl status mqtt_listener.service boot_notifier.service

# Status detalhado
systemctl show mqtt_listener.service

# Ver se estão habilitados no boot
systemctl is-enabled mqtt_listener.service boot_notifier.service
```

### Script de Health Check

```bash
nano /opt/caixa_agua/health_check.sh
```

```bash
#!/bin/bash
# ============================================================
# Script de verificação de saúde do sistema
# Executado a cada 5 minutos via cron
# ============================================================

LOG_FILE="/var/log/health_check.log"

log() {
    echo "$(date '+%Y-%m-%d %H:%M:%S') - $1" >> $LOG_FILE
}

# Verifica serviços
SERVICES=("mqtt_listener" "boot_notifier" "grafana-server")

for service in "${SERVICES[@]}"; do
    if ! systemctl is-active --quiet $service; then
        log "❌ ALERTA: $service não está rodando!"
        # Aqui você pode adicionar notificação (Telegram, e-mail, etc.)
    fi
done

# Verifica espaço em disco
DISK_USAGE=$(df / | tail -1 | awk '{print $5}' | sed 's/%//')
if [ $DISK_USAGE -gt 80 ]; then
    log "⚠️ ALERTA: Disco com ${DISK_USAGE}% de uso!"
fi

# Verifica temperatura do CPU (se disponível)
if command -v vcgencmd &> /dev/null; then
    TEMP=$(vcgencmd measure_temp | cut -d= -f2 | cut -d"'" -f1)
    if (( $(echo "$TEMP > 70" | bc -l) )); then
        log "⚠️ ALERTA: CPU muito quente (${TEMP}°C)!"
    fi
fi

# Verifica tamanho do banco de dados
DB_SIZE=$(du -h /opt/caixa_agua/caixa_agua.db | cut -f1)
log "💾 Tamanho do banco: $DB_SIZE"

log "✅ Health check concluído"
```

```bash
chmod +x /opt/caixa_agua/health_check.sh

# Agendar via cron (a cada 5 minutos)
crontab -e
# Adicionar:
*/5 * * * * /opt/caixa_agua/health_check.sh
```

---

## 🐛 Troubleshooting do Backend

### Problema: ModuleNotFoundError: No module named 'paho'

**Sintoma:**
```
ModuleNotFoundError: No module named 'paho'
```

**Solução:**
```bash
apt install python3-paho-mqtt -y
```

### Problema: ModuleNotFoundError: No module named 'requests'

**Sintoma:**
```
ModuleNotFoundError: No module named 'requests'
```

**Solução:**
```bash
apt install python3-requests -y
```

### Problema: Externally managed environment

**Sintoma:**
```
error: externally-managed-environment
```

**Solução:** Usar `apt` em vez de `pip`:
```bash
apt install python3-paho-mqtt python3-requests -y
```

Ou forçar com pip:
```bash
pip3 install paho-mqtt requests --break-system-packages
```

### Problema: MQTT rc=5 (Not Authorized)

**Sintoma:**
```
❌ Falha na conexão MQTT. Código: 5
```

**Solução:** Credenciais incorretas
- Verificar usuário e senha no script
- Confirmar credenciais no broker HiveMQ
- Verificar se a conta está ativa

### Problema: Serviço não inicia no boot

**Sintoma:** Serviço habilitado mas não executa

**Soluções:**
1. Verificar logs: `journalctl -u mqtt_listener.service`
2. Verificar permissões: `chmod +x /opt/caixa_agua/mqtt_listener.py`
3. Verificar caminho absoluto no ExecStart
4. Verificar se `After=network-online.target` está correto

### Problema: Banco de dados corrompido

**Sintoma:** Erros de SQLite ao salvar leituras

**Solução:**
```bash
# Parar o serviço
systemctl stop mqtt_listener.service

# Verificar integridade
sqlite3 /opt/caixa_agua/caixa_agua.db "PRAGMA integrity_check;"

# Se corrompido, restaurar do backup
gunzip -c /opt/caixa_agua/backups/caixa_agua_ULTIMO.db.gz > /opt/caixa_agua/caixa_agua.db
chmod 666 /opt/caixa_agua/caixa_agua.db

# Reiniciar serviço
systemctl start mqtt_listener.service
```

### Problema: Disco cheio

**Sintoma:** Erros ao salvar no banco

**Solução:**
```bash
# Ver uso do disco
df -h

# Limpar logs antigos
journalctl --vacuum-time=7d

# Limpar backups antigos
find /opt/caixa_agua/backups -name "*.gz" -mtime +30 -delete

# Compactar banco de dados
sqlite3 /opt/caixa_agua/caixa_agua.db "VACUUM;"
```

---

## 📋 Comandos Úteis

### Gerenciamento de Serviços

```bash
# Iniciar/parar/reiniciar
systemctl start mqtt_listener.service
systemctl stop mqtt_listener.service
systemctl restart mqtt_listener.service

# Habilitar/desabilitar no boot
systemctl enable mqtt_listener.service
systemctl disable mqtt_listener.service

# Ver logs
journalctl -u mqtt_listener.service -f
journalctl -u mqtt_listener.service -n 50
```

### Manipulação do Banco

```bash
# Abrir console SQLite
sqlite3 /opt/caixa_agua/caixa_agua.db

# Ver tabelas
.tables

# Ver estrutura
.schema leituras

# Contar registros
SELECT COUNT(*) FROM leituras;

# Sair
.quit

# Backup manual
sqlite3 /opt/caixa_agua/caixa_agua.db ".backup /tmp/backup.db"

# Compactar banco
sqlite3 /opt/caixa_agua/caixa_agua.db "VACUUM;"
```

### Monitoramento

```bash
# Ver processos
ps aux | grep python

# Ver portas abertas
ss -tlnp | grep python

# Ver consumo de recursos
top -u root

# Ver espaço em disco
du -sh /opt/caixa_agua/*
```

---

## 🔐 Permissões de Arquivos

```bash
# Scripts Python (executáveis)
chmod +x /opt/caixa_agua/*.py
chmod +x /opt/caixa_agua/*.sh

# Banco de dados (leitura/escrita)
chmod 666 /opt/caixa_agua/caixa_agua.db

# Pasta de backups
chmod 755 /opt/caixa_agua/backups

# Logs
chmod 644 /var/log/mqtt_listener.log
chmod 644 /var/log/boot_notifier.log
chmod 644 /var/log/caixa_agua_backup.log
chmod 644 /var/log/health_check.log

# Pasta principal
chmod 755 /opt/caixa_agua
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
- [09_Grafana.md](09_Grafana.md) - Configuração do dashboard
- [10_Troubleshooting.md](10_Troubleshooting.md) - Problemas comuns