# Wake-on-LAN con ESP-01 + Blynk

Enciende la PC de escritorio desde el celular, estés o no en casa.

```
 Celular (app Blynk) ──internet──▶ Nube Blynk ◀──TLS (saliente)── ESP-01 ──WiFi──▶ Router ──cable──▶ PC
                                                                 manda el "paquete mágico" por broadcast
```

**No hace falta IP pública fija ni abrir puertos:** el ESP-01 es quien se conecta a Blynk
(conexión saliente), así que da igual que tu router no permita IP estática.

En la app tienes:

- **Botón Encender (V0):** manda el paquete mágico.
- **LED Estado (V1):** indica si la PC está prendida (se actualiza cada 5 s).
- **Mensaje (V2):** "Paquete enviado…", "PC encendida (tardó 35 s)", o un aviso si no arrancó.

---

## 1. Configurar la PC (es lo que más falla)

1. **BIOS/UEFI:** activa *Wake on LAN* / *Power On by PCI-E* / *Resume by PCI-E Device*
   (el nombre cambia según la placa madre). Desactiva **ErP / EuP / Deep Sleep**.
2. **Windows → Administrador de dispositivos → Adaptadores de red → tu tarjeta Ethernet → Propiedades:**
   - Pestaña *Administración de energía*: marca **"Permitir que este dispositivo reactive el equipo"**
     y **"Permitir solo un Magic Packet para reactivar el equipo"**.
   - Pestaña *Opciones avanzadas*: **Wake on Magic Packet = Habilitado** y, si existe,
     **Shutdown Wake-On-Lan = Habilitado**. Si aun así falla, desactiva *Green Ethernet* / *Energy Efficient Ethernet*.
3. **Desactiva el Inicio rápido de Windows:** Panel de control → Opciones de energía →
   *Elegir el comportamiento de los botones de inicio/apagado* → *Cambiar la configuración actualmente no disponible*
   → desmarca **Activar inicio rápido**. Con el inicio rápido activado, el WoL suele fallar después de apagar.
4. **La PC debe estar conectada por cable de red.** El WoL por WiFi prácticamente nunca funciona con la PC apagada.
5. Apágala normalmente; si cortas la corriente con una regleta, el WoL deja de funcionar.

**Sobre la IP fija de Windows:** el encendido funciona por **MAC**, no por IP. La IP solo se usa
para saber si la PC está prendida. Como el router no te deja reservarla, elige una IP **fuera del
rango DHCP** del router (por ejemplo, si el router reparte .2–.100, usa .200). Así ningún otro
equipo recibe la misma IP.

Anota la **MAC** de la tarjeta Ethernet: `ipconfig /all` → *Dirección física* (algo como `A1-B2-C3-D4-E5-F6`).

---

## 2. Configurar Blynk

1. Crea una cuenta en <https://blynk.cloud> e instala la app **Blynk IoT** en el celular.
2. **Developer Zone → My Templates → New Template**: nombre `Wake on LAN`, hardware **ESP8266**, conexión **WiFi**.
3. En la plantilla, pestaña **Datastreams → New Datastream → Virtual Pin**:

   | Pin | Nombre    | Tipo    | Mín/Máx |
   |-----|-----------|---------|---------|
   | V0  | Encender  | Integer | 0 / 1   |
   | V1  | Estado PC | Integer | 0 / 1   |
   | V2  | Mensaje   | String  | —       |

4. **Dashboard del celular** (desde la app, editando la plantilla):
   - **Button** → V0, modo **Push**.
   - **LED** → V1.
   - **Label** → V2.
5. **Devices → New Device → From template** → elige `Wake on LAN`. Blynk te muestra 3 líneas
   (`BLYNK_TEMPLATE_ID`, `BLYNK_TEMPLATE_NAME`, `BLYNK_AUTH_TOKEN`).
6. Copia la plantilla de configuración y pega esas 3 líneas en `wol_blynk/config.h`:

   ```bash
   cp wol_blynk/config.example.h wol_blynk/config.h
   ```

En `wol_blynk/config.h` pon también tu WiFi (debe ser de **2.4 GHz**), la MAC y la IP de la PC.

`config.h` contiene tu clave WiFi y el token de Blynk: está en `.gitignore` y **no debe subirse** al repositorio.

El plan gratuito de Blynk permite 5 dispositivos y 100 000 mensajes al mes. Este programa solo
escribe en Blynk cuando algo cambia, así que gasta unas pocas decenas de mensajes al día.

---

## 3. Programar el ESP-01 con el Arduino UNO

El UNO se usa solo como puente USB-serie. **El ESP-01 funciona a 3.3 V: nunca le conectes 5 V.**

1. Carga en el UNO un sketch vacío (*Archivo → Ejemplos → 01.Basics → BareMinimum*),
   o conecta un cable entre **RESET y GND del UNO**.
2. Pines del ESP-01 (dos filas de cuatro). Compara con los nombres impresos en tu placa antes de conectar:
   **VCC y GND están en esquinas opuestas**, y si los inviertes o le das 5 V, el módulo se quema.

   ```
   GND   GPIO2  GPIO0  RX
   TX    CH_PD  RST    VCC
   ```

   Cableado:

   ```
    Módulo de alimentación
    (riel en 3.3 V)                   ESP-01
    3.3V ───────────────────────┬──── VCC
                                └──── CH_PD / EN
    GND ────────────────────────┬──── GND
                                ├──── GPIO0   (solo mientras programas)
    Arduino UNO                 │
    GND ────────────────────────┘     (tierra común: obligatoria)
    RESET ──── GND del UNO
    pin 1 (TX) ────────────────────── TX
    pin 0 (RX) ──[1kΩ]──┬──────────── RX
                        └──[2kΩ]── GND
   ```

   Antes de conectar el ESP-01, pon el jumper del riel en **3.3 V** y, si tienes multímetro, mídelo.
   Si te equivocas y queda en 5 V, quemas el ESP-01. El 3.3 V del Arduino **no** se conecta.

   Si no tienes 1 kΩ y 2 kΩ, sirve cualquier par con proporción 1:2: 1k/2.2k, 2.2k/4.7k o 10k/20k.

   Detalle de cada pin:

   | ESP-01      | Conectar a                                                    |
   |-------------|---------------------------------------------------------------|
   | VCC         | 3.3 V (ver nota)                                              |
   | CH_PD / EN  | 3.3 V                                                         |
   | GND         | GND (común con el UNO)                                        |
   | TX          | Pin **1 (TX)** del UNO (sí, TX con TX)                        |
   | RX          | Pin **0 (RX)** del UNO **a través de un divisor de voltaje**  |
   | GPIO0       | **GND** solo para programar                                   |
   | GPIO2       | Sin conectar                                                  |
   | RST         | Sin conectar (tócalo a GND un instante para reiniciar)        |

   Divisor para RX (el UNO manda 5 V; el ESP-01 aguanta 3.3 V):

   ```
   UNO pin 0 ──[ 1 kΩ ]──┬── ESP-01 RX
                         │
                      [ 2 kΩ ]
                         │
                        GND
   ```

   **Nota sobre la alimentación:** usa el módulo de protoboard y no el pin 3.3 V del UNO. Con el WiFi
   activo, el ESP-01 pide picos de ~300 mA: el UNO no los da, pero el regulador AMS1117 del módulo sí.
   Si puedes, pon un condensador de 100–470 µF entre VCC y GND, cerca del ESP-01, para suavizar esos picos.

3. Con el módulo apagado y **GPIO0 a GND**, conecta el USB del UNO y luego **enciende el módulo**.
   Al arrancar con GPIO0 a GND, el ESP-01 entra en modo programación.
4. Sube el programa:
   - **Arduino IDE:** Placa *Generic ESP8266 Module* · Flash Size *1MB (FS:none OTA:~502KB)* ·
     Reset Method *no dtr (aka ck)* · Upload Speed *115200* · Puerto del UNO.
   - **arduino-cli** (desde esta carpeta):

     ```bash
     FQBN=esp8266:esp8266:generic:eesz=1M,ResetMethod=ck,FlashMode=dout
     arduino-cli compile --fqbn $FQBN wol_blynk
     arduino-cli upload  --fqbn $FQBN -p /dev/ttyACM0 wol_blynk   # UNO clon con CH340: /dev/ttyUSB0
     ```

     En Arch, si da "permission denied" en el puerto: `sudo usermod -aG uucp $USER` y vuelve a iniciar sesión.
5. **Apaga el módulo, quita el cable de GPIO0 y vuelve a encenderlo.** Ahora arranca el programa.
6. Para ver los mensajes: `arduino-cli monitor -p /dev/ttyACM0 -c baudrate=115200`.
   Deberías ver la conexión a WiFi, la hora NTP, `Ready` de Blynk y `[ESTADO] PC ...`.

---

## 4. Instalación definitiva

- El ESP-01 tiene que estar **encendido siempre** y **en la misma red que la PC**. No lo alimentes
  del USB de la PC, porque al apagarla se queda sin corriente.
- Sirve el mismo módulo de protoboard. Deja solo el ESP-01 (VCC y CH_PD a 3.3 V, GND a GND; nada en
  GPIO0, TX ni RX) y quita el Arduino.
- Para alimentar el módulo, lo mejor es un cargador USB de 5 V: se calienta menos que con 9 V. Si su
  puerto USB es del tipo grande (USB-A), suele ser una salida; en ese caso usa la entrada de 9 V con
  un adaptador de pared de 9 V (7–12 V).
- Prueba primero con el celular en tu WiFi y luego **con datos móviles**, para confirmar que funciona desde fuera.

---

## Problemas comunes

| Síntoma | Causa probable |
|---|---|
| El ESP-01 se reinicia solo o no conecta | Alimentación insuficiente: usa un regulador de 3.3 V aparte. |
| `SSL error` / se queda en la hora NTP | El router bloquea NTP o no hay internet. Revisa el WiFi. |
| La app dice "Paquete enviado" pero la PC no enciende | BIOS, opciones del adaptador o Inicio rápido (sección 1). Comprueba que la MAC sea la de la tarjeta **Ethernet**. |
| La PC enciende pero el LED nunca se pone verde | `PC_IP` no coincide con la IP fija de Windows. |
| El LED dice encendida con la PC suspendida | Algunas tarjetas responden por la PC mientras está en suspensión. Con la PC apagada no pasa. |
| `espcomm_sync failed` / `Failed to connect` al subir | GPIO0 no estaba a GND al reiniciar, o RX/TX invertidos. |
