// ============================================================================
//  config.example.h — Plantilla. Cópiala como config.h y rellena tus datos.
//  No compartas este archivo: contiene tu contraseña WiFi y el token de Blynk.
// ============================================================================
#pragma once

// --- Blynk (Blynk Console > tu dispositivo > "Device Info") -----------------
// Copia y pega las 3 líneas tal cual te las da Blynk.
#define BLYNK_TEMPLATE_ID   "TMPLxxxxxxxxx"
#define BLYNK_TEMPLATE_NAME "Wake on LAN"
#define BLYNK_AUTH_TOKEN    "xxxxxxxxxxxxxxxxxxxxxxxxxxxxxxxx"

// --- Tu red WiFi (solo 2.4 GHz: el ESP-01 no ve redes de 5 GHz) -------------
#define WIFI_SSID  "NombreDeTuRed"
#define WIFI_PASS  "ClaveDeTuRed"

// --- Tu PC -------------------------------------------------------------------
// MAC del adaptador ETHERNET de la PC. En Windows: `ipconfig /all`, campo
// "Dirección física" del adaptador Ethernet. Acepta guiones o dos puntos.
#define PC_MAC  "AA-BB-CC-DD-EE-FF"

// IP fija que le pusiste a la PC en Windows. Solo se usa para saber si
// está encendida (el encendido funciona por MAC, no por IP).
#define PC_IP   "192.168.1.200"
