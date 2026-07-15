/*
 * ============================================================
 *  TEMPLATE DE CREDENCIAIS
 *  Copie este arquivo para "secrets.h" e preencha com seus dados
 * ============================================================
 */
#ifndef SECRETS_H
#define SECRETS_H

// WI-FI
const char* WIFI_SSID     = "SEU_SSID";
const char* WIFI_PASSWORD = "SUA_SENHA_WIFI";

// MQTT (HiveMQ)
const char* MQTT_HOST     = "seu-cluster.hivemq.com";
const int   MQTT_PORT     = 8883;
const char* MQTT_USER     = "seu_usuario";
const char* MQTT_PASSWORD = "sua_senha_mqtt";

// Telegram
const char* TELEGRAM_BOT_TOKEN = "SEU_TOKEN_BOT";
const char* TELEGRAM_CHAT_ID   = "SEU_CHAT_ID";

#endif // SECRETS_H