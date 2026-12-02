// ============================================================================
//  Wake-on-LAN con ESP-01 + Blynk
//
//  El ESP-01 se queda conectado a tu WiFi y a la nube de Blynk (conexión
//  saliente, cifrada con TLS). Cuando presionas el botón en la app de Blynk,
//  desde cualquier lugar, el ESP-01 manda el "paquete mágico" dentro de tu red
//  local y la PC enciende. No hace falta abrir puertos ni IP pública fija.
//
//  Datastreams que debes crear en la plantilla de Blynk:
//    V0  "Encender"   Integer, 0..1  -> widget Button en modo PUSH
//    V1  "Estado PC"  Integer, 0..1  -> widget LED (o Value Display)
//    V2  "Mensaje"    String         -> widget Label
// ============================================================================

#include "config.h"            // Debe ir antes de Blynk (define el template/token)

#define BLYNK_PRINT Serial     // Mensajes de Blynk en el monitor serie (115200)

#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include <BlynkSimpleEsp8266_SSL.h>
#include <lwip/etharp.h>
#include <lwip/netif.h>

// --- Ajustes -----------------------------------------------------------------
const unsigned long INTERVALO_ESTADO_MS    = 5000;    // cada cuánto revisar si la PC está prendida
const unsigned long TIEMPO_MAX_ARRANQUE_MS = 120000;  // cuánto esperar a que arranque tras el WoL
const unsigned long ANTIRREBOTE_MS         = 5000;    // ignora pulsaciones repetidas del botón

#define VPIN_ENCENDER V0
#define VPIN_ESTADO   V1
#define VPIN_MENSAJE  V2

// --- Estado ------------------------------------------------------------------
BlynkTimer timer;
WiFiUDP udp;

uint8_t   pcMac[6];
IPAddress pcIp;

bool          estadoPc           = false;  // último estado enviado a Blynk
bool          estadoEnviado      = false;  // false = hay que (re)enviarlo
bool          esperandoArranque  = false;
unsigned long inicioEspera       = 0;
unsigned long ultimaPulsacion    = 0;
bool          huboPulsacion      = false;

// ----------------------------------------------------------------------------
// Convierte "AA-BB-CC-DD-EE-FF" o "AA:BB:CC:DD:EE:FF" a 6 bytes.
bool parsearMac(const char* texto, uint8_t* salida) {
  unsigned int b[6];
  if (sscanf(texto, "%x%*c%x%*c%x%*c%x%*c%x%*c%x",
             &b[0], &b[1], &b[2], &b[3], &b[4], &b[5]) != 6) {
    return false;
  }
  for (int i = 0; i < 6; i++) {
    if (b[i] > 0xFF) return false;
    salida[i] = (uint8_t)b[i];
  }
  return true;
}

// Paquete mágico: 6 bytes 0xFF seguidos de la MAC repetida 16 veces.
// Se manda por broadcast a los puertos 9 y 7, varias veces por si se pierde uno.
void enviarPaqueteMagico() {
  uint8_t paquete[102];
  memset(paquete, 0xFF, 6);
  for (int i = 1; i <= 16; i++) {
    memcpy(&paquete[i * 6], pcMac, 6);
  }

  const IPAddress broadcastRed = WiFi.broadcastIP();          // p. ej. 192.168.1.255
  const IPAddress broadcastGlobal(255, 255, 255, 255);
  const uint16_t puertos[] = {9, 7};

  for (int repeticion = 0; repeticion < 3; repeticion++) {
    for (uint16_t puerto : puertos) {
      udp.beginPacket(broadcastRed, puerto);
      udp.write(paquete, sizeof(paquete));
      udp.endPacket();
    }
    udp.beginPacket(broadcastGlobal, 9);
    udp.write(paquete, sizeof(paquete));
    udp.endPacket();
    delay(20);
  }
  Serial.printf("[WOL] Paquete mágico enviado a %s\n", PC_MAC);
}

// ¿La PC está encendida? Se pregunta por ARP ("¿quién tiene esta IP?").
// Windows contesta ARP aunque su firewall bloquee el ping, así que es fiable.
bool pcEncendida() {
  if (WiFi.status() != WL_CONNECTED || netif_default == nullptr) return false;

  ip4_addr_t ip;
  IP4_ADDR(&ip, pcIp[0], pcIp[1], pcIp[2], pcIp[3]);

  // Se vacía la caché ARP para no confundir una respuesta vieja (de cuando la PC
  // estaba prendida) con una actual. Las demás entradas se vuelven a resolver solas.
  etharp_cleanup_netif(netif_default);

  for (int intento = 0; intento < 3; intento++) {
    etharp_request(netif_default, &ip);
    const unsigned long t0 = millis();
    while (millis() - t0 < 300) {
      delay(10);  // deja que la pila de red procese la respuesta
      struct eth_addr*   macEncontrada;
      const ip4_addr_t*  ipEncontrada;
      if (etharp_find_addr(netif_default, &ip, &macEncontrada, &ipEncontrada) >= 0) {
        return true;
      }
    }
  }
  return false;
}

void mostrarMensaje(const String& texto) {
  Serial.println("[MSG] " + texto);
  Blynk.virtualWrite(VPIN_MENSAJE, texto);
}

// Se llama cada INTERVALO_ESTADO_MS. Solo escribe en Blynk cuando algo cambia,
// para no gastar mensajes del plan gratuito.
void revisarEstado() {
  if (!Blynk.connected()) return;

  const bool encendida = pcEncendida();

  if (esperandoArranque) {
    const unsigned long transcurrido = millis() - inicioEspera;
    if (encendida) {
      esperandoArranque = false;
      mostrarMensaje("PC encendida (tardó " + String(transcurrido / 1000) + " s)");
    } else if (transcurrido > TIEMPO_MAX_ARRANQUE_MS) {
      esperandoArranque = false;
      mostrarMensaje("La PC no respondió en " + String(TIEMPO_MAX_ARRANQUE_MS / 1000) +
                     " s. Revisa la configuración WoL de la PC.");
    }
  }

  if (!estadoEnviado || encendida != estadoPc) {
    estadoPc      = encendida;
    estadoEnviado = true;
    Blynk.virtualWrite(VPIN_ESTADO, encendida ? 1 : 0);
    Serial.printf("[ESTADO] PC %s\n", encendida ? "ENCENDIDA" : "apagada");
  }
}

// Botón "Encender" de la app (modo push: manda 1 al presionar y 0 al soltar).
BLYNK_WRITE(VPIN_ENCENDER) {
  if (param.asInt() != 1) return;

  if (huboPulsacion && millis() - ultimaPulsacion < ANTIRREBOTE_MS) return;
  huboPulsacion   = true;
  ultimaPulsacion = millis();

  if (pcEncendida()) {
    mostrarMensaje("La PC ya está encendida");
    estadoEnviado = false;  // fuerza a refrescar el LED
    revisarEstado();
    return;
  }

  enviarPaqueteMagico();
  esperandoArranque = true;
  inicioEspera      = millis();
  mostrarMensaje("Paquete enviado, esperando a que arranque...");
}

// Cada vez que el ESP-01 (re)conecta con Blynk, vuelve a publicar el estado.
// Ojo: NO se sincroniza V0, para que una reconexión jamás encienda la PC sola.
BLYNK_CONNECTED() {
  estadoEnviado = false;
  revisarEstado();
}

// --- WiFi con diagnóstico -------------------------------------------------------
WiFiEventHandler alDesconectar;

const char* explicarMotivo(int motivo) {
  switch (motivo) {
    case WIFI_DISCONNECT_REASON_NO_AP_FOUND:
      return "no encuentra la red (nombre mal escrito, red de 5 GHz o señal muy débil)";
    case WIFI_DISCONNECT_REASON_AUTH_FAIL:
      return "autenticación rechazada (¿clave incorrecta o router solo WPA3?)";
    case WIFI_DISCONNECT_REASON_4WAY_HANDSHAKE_TIMEOUT:
    case WIFI_DISCONNECT_REASON_HANDSHAKE_TIMEOUT:
      return "clave incorrecta (lo más probable)";
    case WIFI_DISCONNECT_REASON_ASSOC_FAIL:
      return "el router rechazó la conexión (¿filtro MAC o WPA3?)";
    case WIFI_DISCONNECT_REASON_AUTH_EXPIRE:
      return "el router no respondió a tiempo (señal débil o router saturado)";
    case WIFI_DISCONNECT_REASON_BEACON_TIMEOUT:
      return "se perdió la señal";
    default:
      return "otro motivo";
  }
}

const char* nombreCifrado(uint8_t tipo) {
  switch (tipo) {
    case ENC_TYPE_NONE: return "abierta";
    case ENC_TYPE_WEP:  return "WEP";
    case ENC_TYPE_TKIP: return "WPA";
    case ENC_TYPE_CCMP: return "WPA2";
    case ENC_TYPE_AUTO: return "WPA/WPA2";
    default:            return "?";
  }
}

void listarRedes() {
  Serial.println("[WIFI] Redes que ve el ESP-01:");
  const int n = WiFi.scanNetworks();
  if (n <= 0) Serial.println("  (ninguna)");
  for (int i = 0; i < n; i++) {
    Serial.printf("  \"%s\"  %d dBm  canal %d  %s\n", WiFi.SSID(i).c_str(), WiFi.RSSI(i),
                  WiFi.channel(i), nombreCifrado(WiFi.encryptionType(i)));
  }
  WiFi.scanDelete();
}

// Conecta al WiFi mostrando por qué falla. Cada 30 s sin éxito lista las redes
// visibles y reintenta. Una vez conectado, el ESP8266 se reconecta solo.
void conectarWiFi() {
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.hostname("wol-esp01");
  alDesconectar = WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected& e) {
    Serial.printf("[WIFI] Sin conexión, motivo %d: %s\n", e.reason, explicarMotivo(e.reason));
  });

  Serial.printf("[WIFI] Conectando a \"%s\"...\n", WIFI_SSID);
  WiFi.begin(WIFI_SSID, WIFI_PASS);

  unsigned long inicio = millis();
  while (WiFi.status() != WL_CONNECTED) {
    delay(500);
    if (millis() - inicio > 30000) {
      listarRedes();
      Serial.printf("[WIFI] Reintentando \"%s\"...\n", WIFI_SSID);
      WiFi.begin(WIFI_SSID, WIFI_PASS);
      inicio = millis();
    }
  }
  Serial.printf("[WIFI] Conectado. IP %s, señal %d dBm\n",
                WiFi.localIP().toString().c_str(), WiFi.RSSI());
}

// ----------------------------------------------------------------------------
void setup() {
  Serial.begin(115200);
  delay(100);
  Serial.println();
  Serial.println("=== WOL ESP-01 + Blynk ===");

  const bool macOk = parsearMac(PC_MAC, pcMac);
  const bool ipOk  = pcIp.fromString(PC_IP);
  while (!macOk || !ipOk) {
    if (!macOk) Serial.println("ERROR: PC_MAC en config.h no es válida (formato AA-BB-CC-DD-EE-FF)");
    if (!ipOk)  Serial.println("ERROR: PC_IP en config.h no es válida (formato 192.168.1.50)");
    delay(5000);
  }

  conectarWiFi();
  Blynk.config(BLYNK_AUTH_TOKEN);  // TLS hacia blynk.cloud; Blynk.run() reconecta solo
  Blynk.connect();

  timer.setInterval(INTERVALO_ESTADO_MS, revisarEstado);
}

void loop() {
  Blynk.run();
  timer.run();
}
