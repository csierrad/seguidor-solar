# Seguidor solar ESP32 (SBC26T08) – firmware

Proyecto ESP-IDF 6.1.1 para ESP32-S3. Parte de la base de la entrega6
(Wi-Fi con portal de configuración, ThingsBoard por MQTT, OTA con rollback, SNTP
y gestión de energía).

## Estado: fase 5 (dashboard de ThingsBoard)

| Archivo | Origen | Qué hace |
|---|---|---|
| `main/main.c` | entrega6, reorganizado | Arranque; cada servicio en su propia tarea |
| `components/app_state/system_state.c` | nuevo | Estado compartido (sensores, ángulos, modo) con mutex |
| `components/sensors/sensors.c` | nuevo (base: LDR de la entrega6) | 4 LDR + 2 paneles por ADC1: calibración a mV, sobremuestreo, media móvil, V/P/ganancia |
| `components/actuators/servo.c` | nuevo | Servos de azimut y elevación: PWM LEDC 50 Hz, límites, movimiento suave, ejes escalonados, corte del pulso en reposo |
| `components/tracker/tracker.c` | nuevo | Seguimiento en dos ejes (un eje cada vez): error entre lados, margen porcentual con histéresis, paso proporcional, modos y aparcado nocturno |
| `components/cloud/thingsboard_client.c` | entrega6, generalizado | Telemetría JSON, atributos, RPC con dispatcher |
| `components/cloud/ota_manager.c`, `sntp_service.c` | entrega6 | OTA desde ThingsBoard y hora real |
| `components/connectivity/wifi_*.c`, `web_server.c` | entrega6 | Conexión Wi-Fi y portal en 192.168.4.1 |

## Estructura

Cada carpeta de `components/` es un componente de ESP-IDF con su `CMakeLists.txt`,
las cabeceras públicas en `include/` y, si tiene opciones, su propio `Kconfig`.

```
software/
├── main/                    arranque (main.c) y menús de los módulos que aún no existen
├── components/
│   ├── app_state/           estado compartido del sistema (system_state)
│   ├── connectivity/        Wi-Fi STA/SoftAP, portal web, credenciales en SPIFFS
│   ├── cloud/               ThingsBoard (MQTT), OTA y SNTP
│   ├── sensors/             LDR y medida de los paneles (ADC1)
│   ├── actuators/           servos de azimut y elevación (LEDC)
│   ├── tracker/             algoritmo de seguimiento y modos
│   └── display/             (opcional) pantalla OLED
├── spiffs_data/             imagen SPIFFS (wifi_config.txt)
└── partitions.csv
```

Dependencias: `main` usa todos los componentes; `tracker` usa `app_state`, `actuators` y `cloud` (para pausar durante la OTA); `cloud` usa `app_state` y `actuators`; `sensors` y `actuators` usan `app_state`.
Las dependencias externas `espressif/mqtt` y `espressif/cjson` están en
`components/cloud/idf_component.yml`.

Se ha eliminado el display de 7 segmentos (BCD) y el módulo del LDR único.

## Conexionado de los sensores (fase 2)

| Señal | GPIO (ADC1) | Montaje |
|---|---|---|
| LDR superior izquierda (SI) | 1 (canal 0) | 3V3 → LDR → GPIO → 10 kΩ → GND (más luz = más tensión) |
| LDR superior derecha (SD) | 2 (canal 1) | igual |
| LDR inferior izquierda (II) | 4 (canal 3) | igual |
| LDR inferior derecha (ID) | 5 (canal 4) | igual |
| Panel móvil | 6 (canal 5) | carga 100 Ω en paralelo con el panel; divisor 33 kΩ (arriba) / 10 kΩ (abajo) al GPIO; GND común |
| Panel fijo | 7 (canal 6) | igual |

Cálculos: `V_panel = V_pin · (R_top + R_bottom) / R_bottom`, `P = V² / R_carga`,
`ganancia = (P_movil − P_fijo) / P_fijo · 100` (0 si el panel fijo da menos de 0,5 mW).
Todos los valores (canales, resistencias, muestreo, filtro) se cambian en menuconfig.

## Servos (fase 3)

| Servo | GPIO | Límites por defecto |
|---|---|---|
| Azimut (base) | 15 | 0–180° |
| Elevación (soporte) | 16 | 0–90° |

Alimentación de los servos con una fuente de 5 V aparte (≥ 2 A), GND común con el ESP32 y
un condensador de 470–1000 µF. La señal de cada servo va directa al GPIO.

- Al arrancar van a la posición de aparcado (azimut 0°, elevación 10°).
- Se mueven a 60°/s como máximo y de uno en uno (primero azimut, luego elevación).
- Si están quietos 0,8 s se corta el pulso (ahorro y sin zumbido). Si la elevación se cae
  por el peso del panel, desactiva *Cortar el pulso cuando el servo está quieto*.
- *Barrido de prueba al arrancar* recorre cada eje de su mínimo a su máximo.

## Seguimiento (fase 4)

Cada 250 ms, con el panel quieto desde hace al menos 1,2 s:

- `err_az = (SI + II) − (SD + ID)` y `err_el = (SI + SD) − (II + ID)` (mV).
- Cada error se pasa a porcentaje de la luz media de un lado: `|err| / ((SI+SD+II+ID) / 2) × 100`.
- Un eje está fuera de margen cuando su porcentaje supera el margen (10 %) y vuelve a estar centrado
  cuando baja de la mitad (5 %, histéresis). Al ser relativo, vale igual con sol fuerte que con nubes.
- **Un eje cada vez**: de los ejes fuera de margen se mueve solo el de mayor porcentaje, un paso de
  `error (V) × 10°/V` entre 0,5° y el paso máximo (3°). Cuando el otro eje pasa a ser mayor, se cambia.
  Si los dos están dentro del margen, el panel se queda quieto. Un eje en su tope se salta.
- **AUTO**: sigue la luz. Si la media de las LDR está por debajo de 200 mV durante 5 min, aparca.
- **PARKED**: va a la posición de aparcado. Si aparcó por la noche, vuelve a AUTO tras 60 s con luz.
- **MANUAL**: no hace nada; los ángulos se fijan con `setAngles` / `step`.
- Durante una OTA no se mueve.

Calibración con una linterna: si el panel se aleja de la luz en un eje, activa
*Invertir el sentido de corrección* de ese eje. Si oscila o no para nunca, sube el margen (atributo
`margen_pct`) o baja la ganancia; si es lento, sube `paso_max` o la ganancia.

## Configuración (`idf.py menuconfig`)

Los menús de Wi-Fi, ThingsBoard, OTA/SNTP, sensores, servos y seguimiento están en *Component config*; el de la OLED, en la raíz.

- **ThingsBoard**: servidor, access token y periodo de envío.
- **OTA y SNTP**: título y versión del firmware (`seguidor_solar`, `0.1.0`).
- **Seguidor solar – Sensores / Medida de paneles / Servos / Seguimiento / Pantalla OLED**:
  pines, divisor y carga de los paneles, límites de los servos, margen de seguimiento y OLED opcional.

## ThingsBoard

Telemetría: `ldr_si, ldr_sd, ldr_ii, ldr_id, v_movil, v_fijo, p_movil_mw, p_fijo_mw,
ganancia_pct, err_az, err_el, az_deg, el_deg, modo, rssi, uptime_s, heap_libre`.

Atributos compartidos: `periodo_envio_s` (1–60), `margen_pct` (1–50), `paso_max`, `fw_title`, `fw_version`.

RPC: `checkFirmware`, `getState`, `setMode` (`"auto"`, `"manual"`, `"park"`), `park`,
`setAngles` (`{"az": 90, "el": 45}`, pasa a manual) y `step`
(`{"eje": "az", "delta": 5}` o `{"az": 5, "el": -5}`, pasa a manual).
Para widgets del dashboard: `setAz` y `setEl` (params = número de grados, pasan a manual) y
`setMode` también acepta `true` (auto) / `false` (manual).

## Compilar

```
idf.py set-target esp32s3   # solo si se borra sdkconfig
idf.py build flash monitor
```
