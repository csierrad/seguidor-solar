# Seguidor solar de dos ejes con ESP32

**Sistemas Basados en Computador (SBC) · Grado en Ingeniería de Computadores**  
ETSI Sistemas Informáticos · Universidad Politécnica de Madrid

## 1. Grupo: SBC26T08
**Espacio de trabajo:** [SharePoint SBC26T08](https://upm365.sharepoint.com/sites/SBC26T08)

| Miembro | Nombre y apellidos                   |
| ------- | ------------------------------------ |
| 1       | David Coca Rodríguez                 |
| 2       | Celia Cogolludo García               |
| 3       | Carlos Sierra Doncel (jefe de grupo) |
| 4       | Guillermo Gómez Ortega               |

## 2. Objetivo del proyecto

Desarrollar un seguidor solar económico que oriente automáticamente un panel solar hacia el sol y permita cuantificar la ganancia obtenida frente a un panel idéntico fijo. Un ESP32-S3 lee cuatro fotorresistencias (LDR) colocadas en cruz y separadas por paredes que hacen sombra, y mueve el panel rotándolo y elevándolo con dos servos SG90. Al mismo tiempo mide la tensión y la potencia de los dos paneles y calcula la ganancia del panel móvil respecto al fijo. Todos los datos se envían por Wi-Fi a ThingsBoard, desde donde también se puede cambiar el modo de funcionamiento, mover el panel a mano, ajustar los parámetros del seguimiento y actualizar el firmware de forma remota (OTA).

## 3. Prototipo final

![Seguidor solar montado, con el panel móvil, la cruz de LDR y la protoboard](pruebas/evidencias_construccion/prototipo_final.png)

*Prototipo final: estructura de cartón con el servo de azimut en la base, el de elevación en el soporte, la cruz de LDR junto al panel y el ESP32-S3 sobre la protoboard.*

![Diseño inicial y vistas del montaje real](pruebas/evidencias_construccion/collage_vistas.png)

*Diseño inicial y vistas del montaje real (sin cables, para que se vea la estructura).*

## 4. Lista de componentes (Bill of Materials, BOM)

| Componente / modelo | Cantidad | Función |
| --- | ---: | --- |
| Placa de desarrollo ESP32-S3 (4 MB de flash) | 1 | Procesamiento, ADC, PWM y Wi-Fi |
| Servomotor SG90 | 2 | Giro en azimut (base) y elevación (soporte) |
| Fotorresistencia (LDR) | 4 | Detección de la dirección de la luz |
| Resistencia 10 kΩ | 4 | Divisor de cada LDR |
| Panel solar pequeño | 2 | Panel móvil y panel fijo de referencia |
| Resistencia 100 Ω | 2 | Carga de cada panel (P = V² / R) |
| Resistencia 33 kΩ | 2 | Divisor de tensión de cada panel (rama superior) |
| Resistencia 10 kΩ | 2 | Divisor de tensión de cada panel (rama inferior) |
| Cable USB (5 V del ordenador) | 1 | Alimentación del ESP32 y de los servos |
| Protoboard | 1 | Montaje y conexiones |
| Cables Dupont | ~30 | Interconexión |
| Estructura de cartón del seguidor y tabiques de sombra | 1 | Soporte mecánico del panel y de las LDR |

## 5. Arquitectura del sistema

### 5.1. Arquitectura lógica del firmware

El firmware es un proyecto ESP-IDF dividido en componentes, cada uno con su propia tarea de FreeRTOS:

| Componente     | Función                                                                                                                                                                  |
| -------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------ |
| `connectivity` | Wi-Fi en modo estación; si no hay credenciales o no conecta, punto de acceso `ESP32_Config` con portal web en 192.168.4.1.                                               |
| `sensors`      | Lee las 4 LDR y los 2 paneles cada 100 ms y suaviza las lecturas para quitar el ruido. Con eso calcula la tensión y la potencia de cada panel y la ganancia del seguidor |
| `actuators`    | Mueve los dos servos (giro y elevación) despacio y sin pasarse de sus límites, un eje cada vez. Cuando están quietos los deja en reposo.                                 |
| `tracker`      | Cada 250 ms decide si tiene que mover el panel. Funciona en automático, en manual o aparcado, y por la noche se aparca solo.                                             |
| `cloud`        | Cliente MQTT de ThingsBoard (telemetría, atributos y RPC), OTA y SNTP                                                                                                    |
| `app_state`    | Estado compartido entre tareas (lecturas, ángulos, modo, parámetros) protegido con mutex                                                                                 |

**Algoritmo de seguimiento.** Las 4 LDR están separadas por unas paredes de cartón que hacen sombra, así que si el sol no está de frente unas reciben más luz que otras. Para saber hacia dónde mover el panel comparamos:

- **Rotación:** la luz de las dos LDR de la izquierda con la de las dos de la derecha.
- **Elevación:** la luz de las dos LDR de arriba con la de las dos de abajo.

Si la diferencia entre los dos lados es mayor que un margen (un 10 % por defecto, que se puede cambiar desde ThingsBoard), el panel gira un poco hacia el lado con más luz. Cuanto mayor es la diferencia, más grande es el paso, hasta un máximo de 3°. Para que no dé tirones, solo movemos un eje cada vez: el que esté más descentrado. Después de cada movimiento esperamos un poco a que se estabilicen las lecturas antes de volver a comparar. Cuando los dos lados reciben más o menos la misma luz, el panel se queda quieto. Como el margen es un porcentaje, funciona igual con mucho sol que con nubes.

**Modos.** El seguidor tiene tres modos:

- **Automático:** sigue la luz. Si durante 5 minutos casi no hay luz (por ejemplo, de noche), se va a la posición de aparcado y vuelve a seguir el sol cuando hay luz otra vez.
- **Manual:** el panel solo se mueve cuando lo pedimos desde ThingsBoard.
- **Aparcado:** el panel vuelve a su posición inicial.

Mientras se está actualizando el firmware, el panel no se mueve.

### 5.2. Parámetros técnicos del firmware

| Parámetro                                        | Valor configurado                                                  | Referencia                                      |
| ------------------------------------------------ | ------------------------------------------------------------------ | ----------------------------------------------- |
| ESP-IDF                                          | 6.1.1                                                              | [dependencies.lock](dependencies.lock)          |
| Microcontrolador                                 | ESP32-S3, 4 MB de flash                                            | [sdkconfig.defaults](sdkconfig.defaults)        |
| Firmware                                         | `seguidor_solar` v0.1.0                                            | [sdkconfig](sdkconfig)                          |
| Componentes `espressif/mqtt` y `espressif/cjson` | 1.1.0 y 1.7.19~2                                                   | [dependencies.lock](dependencies.lock)          |
| Servidor IoT                                     | `eu.thingsboard.cloud` (MQTT)                                      | [sdkconfig](sdkconfig)                          |
| Periodo de envío de telemetría                   | 5 s (1–60 s con `periodo_envio_s`)                                 | [sdkconfig](sdkconfig)                          |
| Muestreo de sensores                             | 100 ms, 8 lecturas por muestra, media de 10 muestras               | [sdkconfig](sdkconfig)                          |
| Periodo del lazo de seguimiento                  | 250 ms (espera de 1,2 s tras mover)                                | [sdkconfig](sdkconfig)                          |
| Margen de parada                                 | 10 % (1–50 % con `margen_pct`), mismo umbral para arrancar y parar | [sdkconfig](sdkconfig)                          |
| Paso máximo y ganancia                           | 3° por ciclo, 10 °/V                                               | [sdkconfig](sdkconfig)                          |
| Límites de los servos                            | Azimut 0–180°, elevación 44–143° (o los calibrados en NVS)         | [sdkconfig](sdkconfig)                          |
| Velocidad de los servos                          | 60 °/s (10 °/s en el primer movimiento tras arrancar)              | [sdkconfig](sdkconfig)                          |
| Posición de aparcado                             | Azimut 0°, elevación 60°                                           | [sdkconfig](sdkconfig)                          |
| Umbral y retardo de noche                        | 200 mV durante 300 s                                               | [sdkconfig](sdkconfig)                          |
| Divisor y carga de los paneles                   | 33 kΩ / 10 kΩ, carga de 100 Ω                                      | [sdkconfig](sdkconfig)                          |
| Comprobación OTA diaria                          | 03:00 (hora local, CET/CEST)                                       | [sdkconfig](sdkconfig)                          |
| Búfer de descarga OTA                            | 4096 bytes                                                         | [ota_manager.c](components/cloud/ota_manager.c) |
| Particiones OTA                                  | `ota_0`, `ota_1` (1792 KiB cada una) y `storage` SPIFFS (384 KiB)  | [partitions.csv](partitions.csv)                |

## 6. Diseño electrónico y conexiones

### 6.1. Circuito esquemático

![Esquema de conexiones del seguidor solar](pruebas/evidencias_construccion/esquema_conexiones.png)

**Herramienta:** dibujado en SVG ([esquema_conexiones.svg](pruebas/evidencias_construccion/esquema_conexiones.svg))

Cada LDR forma un divisor con una resistencia de 10 kΩ a masa (3V3 → LDR → GPIO → 10 kΩ → GND), de modo que más luz da más tensión. Cada panel tiene una carga de 100 Ω en paralelo y un divisor de 33 kΩ / 10 kΩ hacia el GPIO, para que su tensión quepa en el rango del ADC (unos 3,1 V con atenuación de 12 dB). Los servos se alimentan con los 5 V del USB del ordenador, con masa común con el ESP32; la señal de cada servo va directa al GPIO.

El firmware calcula `V_panel = V_pin · (R_sup + R_inf) / R_inf`, `P = V² / R_carga` y `ganancia = (P_móvil − P_fijo) / P_fijo · 100` (0 si el panel fijo da menos de 0,5 mW).

### 6.2. Pinout de conexiones

| Pin ESP32-S3                | Componente(s)                   | Pin periférico                        | Señal / función    |
| --------------------------- | ------------------------------- | ------------------------------------- | ------------------ |
| GPIO1 (ADC1_CH0)            | LDR superior izquierda (SI)     | Unión LDR–10 kΩ                       | Entrada analógica  |
| GPIO2 (ADC1_CH1)            | LDR superior derecha (SD)       | Unión LDR–10 kΩ                       | Entrada analógica  |
| GPIO4 (ADC1_CH3)            | LDR inferior izquierda (II)     | Unión LDR–10 kΩ                       | Entrada analógica  |
| GPIO5 (ADC1_CH4)            | LDR inferior derecha (ID)       | Unión LDR–10 kΩ                       | Entrada analógica  |
| GPIO6 (ADC1_CH5)            | Panel móvil                     | Punto medio del divisor 33 kΩ / 10 kΩ | Tensión del panel  |
| GPIO7 (ADC1_CH6)            | Panel fijo                      | Punto medio del divisor 33 kΩ / 10 kΩ | Tensión del panel  |
| GPIO15                      | Servo de azimut                 | Señal (naranja)                       | PWM 50 Hz          |
| GPIO16                      | Servo de elevación              | Señal (naranja)                       | PWM 50 Hz          |
| 3V3                         | Las 4 LDR                       | Extremo superior del divisor          | Alimentación 3,3 V |
| 5 V del USB del ordenador   | Servos                          | VCC (rojo)                            | Alimentación 5 V   |
| GND                         | Todo, incluido el USB de 5 V    | GND                                   | Masa común         |


![Montaje real sobre protoboard](pruebas/evidencias_construccion/conexiones.jpg)

*Montaje real del ESP32-S3, los divisores de las LDR y de los paneles sobre la protoboard.*

## 7. Casos de uso y vídeos demostrativos

**🎬 [Vídeo de demostración (con subtítulos)](pruebas/evidencias_funcionamiento/video_demo_con_subt%C3%ADtulos.mp4)** · 4:01 min

El vídeo explica primero el tablero de ThingsBoard (00:08–01:58), después el control manual (01:59–02:38), el modo automático con una fuente de luz externa (02:39–03:39) y por último el aparcado (03:40–03:56). La tabla sigue el orden del vídeo; los casos que no aparecen en él van al final.

| ID    | Caso de uso                        | Acción del usuario o evento                                               | Resultado esperado                                                                              |      Vídeo (MM:SS)       | Evidencia visual                                                                                  |
| ----- | ---------------------------------- | ------------------------------------------------------------------------- | ----------------------------------------------------------------------------------------------- | :----------------------: | ------------------------------------------------------------------------------------------------- |
| CU-01 | Monitorizar y comparar los paneles | Abrir el tablero de ThingsBoard                                           | Se ven en tiempo real las LDR, los ángulos y la tensión, potencia y ganancia de los dos paneles |       00:16–01:47        | Sí: se explica cada widget del tablero y los valores de las LDR                                   |
| CU-02 | Mover el panel a mano              | Usar los deslizadores y botones de ThingsBoard (`setAz`, `setEl`, `step`) | El panel pasa a modo manual y va a la posición pedida                                           |       01:59–02:38        | Sí: deslizadores de elevación y rotación y botones de ajuste fino                                 |
| CU-03 | Seguir la luz                      | Activar el modo automático y mover una fuente de luz                      | El panel corrige un eje cada vez hasta que las LDR reciben la misma luz                         |       02:39–03:39        | Sí: se igualan las LDR y el panel sigue una linterna a izquierda y derecha                        |
| CU-04 | Aparcar el panel                   | Pulsar *Aparcar* o estar 5 min sin luz                                    | El panel vuelve a la posición de aparcado                                                       | 01:49–01:55, 03:40–03:56 | Parcial: se explica el botón y se ve el panel volver a la posición inicial, sin esperar los 5 min |
| CU-05 | Actualizar el firmware             | Pulsar *Buscar actualización* o asignar un nuevo firmware en ThingsBoard  | El dispositivo descarga la imagen, reinicia y la valida                                         |       01:56–01:58        | Parcial: solo se explica el botón *Buscar actualización*                                          |
| CU-06 | Configurar el Wi-Fi                | Conectarse a la red `ESP32_Config` y abrir 192.168.4.1                    | Se guardan las credenciales y el dispositivo se conecta a la red                                |            —             | No sale en el vídeo; capturas en el [apartado 8.1](#81-punto-de-acceso-y-configuración): [conexión](pruebas/evidencias_funcionamiento/estacion_wifi_1.png), [formulario](pruebas/evidencias_funcionamiento/estacion_wifi_2.png) y [confirmación](pruebas/evidencias_funcionamiento/estacion_wifi_3.png) |

## 8. EVIDENCIAS sobre implementación de los retos de la asignatura

**Sí** significa que la funcionalidad está implementada; **No*** indica que no consta su implementación.

| Funcionalidad                                              | ¿Implementado? | Descripción / evidencia                                                                                   |
| ---------------------------------------------------------- | :------------: | --------------------------------------------------------------------------------------------------------- |
| Sensores                                                   |       Sí       | 4 LDR y medida de tensión de 2 paneles por ADC1 calibrado en mV (CU-01, CU-03)                            |
| Actuadores                                                 |       Sí       | 2 servos SG90 en azimut y elevación (CU-02, CU-03)                                                        |
| Plataforma IoT                                             |       Sí       | ThingsBoard por MQTT: telemetría, atributos compartidos y RPC (CU-01, CU-02)                       |
| ↳ Paneles de monitorización de datos                       |       Sí       | Panel con LDR, ángulos, tensión, potencia y ganancia, y controles de modo y ángulo (CU-01, CU-02)         |
| ↳ Alarmas y reglas                                         |    Parcial     | Cadena de reglas que envía un resumen periódico a Telegram (apartado 8.3); no hay alarmas configuradas   |
| Punto de acceso para configurar Wi-Fi y/u otros parámetros |       Sí       | Red `ESP32_Config` con portal web para SSID y contraseña, guardados en SPIFFS (CU-06)                     |
| Telegram unidireccional                                    |       Sí       | Envío periódico de un resumen de los datos a un bot de Telegram (apartado 8.3)                            |
| Telegram bidireccional                                     |       No       | No implementado                                                                                           |
| Bluetooth                                                  |      No*       | No se usa                                                                                                 |
| Actualización remota de firmware (OTA)                     |       Sí       | Desde ThingsBoard, con comprobación diaria, por cambio de atributo y por RPC, y con rollback (CU-05)      |
| Estrategias de ahorro de consumo                           |       Sí       | DFS y light sleep automático, Wi-Fi en modem sleep entre envíos y corte del pulso de los servos en reposo |

### 8.0. Trazabilidad de los retos en el código fuente

| Funcionalidad    | Implementación documentada                                                                                                                                                                                                                                                     | Evidencia           |
| ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------- |
| Sensores         | [sensors.c](components/sensors/sensors.c), [Kconfig](components/sensors/Kconfig)                                                                                                                                                                                               | CU-01, CU-03        |
| Actuadores       | [servo.c](components/actuators/servo.c), [Kconfig](components/actuators/Kconfig)                                                                                                                                                                                               | CU-02, CU-03        |
| Seguimiento      | [tracker.c](components/tracker/tracker.c), [Kconfig](components/tracker/Kconfig)                                                                                                                                                                                               | CU-03, CU-04        |
| IoT              | [thingsboard_client.c](components/cloud/thingsboard_client.c), [system_state.c](components/app_state/system_state.c)                                                                                                                                                           | CU-01, CU-02         |
| Paneles y reglas | Configuración externa en ThingsBoard: tablero y cadena de reglas con el envío a Telegram (apartados 8.2 y 8.3)                                                                                                                                                                 | CU-01               |
| Access Point     | [wifi_softap_conection.c](components/connectivity/wifi_softap_conection.c), [web_server.c](components/connectivity/web_server.c), [wifi_config_storage.c](components/connectivity/wifi_config_storage.c), [wifi_sta_conection.c](components/connectivity/wifi_sta_conection.c) | CU-06               |
| OTA              | [ota_manager.c](components/cloud/ota_manager.c), [sntp_service.c](components/cloud/sntp_service.c), [partitions.csv](partitions.csv)                                                                                                                                           | CU-05               |
| Bajo consumo     | [main.c](main/main.c), [thingsboard_client.c](components/cloud/thingsboard_client.c), [servo.c](components/actuators/servo.c)                                                                                                                                                  | —                   |

### 8.1. Punto de acceso y configuración

**1. Conexión a la red `ESP32_Config`**

![Conexión del ordenador a la red ESP32_Config](pruebas/evidencias_funcionamiento/estacion_wifi_1.png)

**2. Formulario de configuración en 192.168.4.1**

![Formulario de configuración Wi-Fi](pruebas/evidencias_funcionamiento/estacion_wifi_2.png)

**3. Configuración guardada**

![Confirmación de configuración guardada](pruebas/evidencias_funcionamiento/estacion_wifi_3.png)

Al arrancar, el dispositivo busca credenciales Wi-Fi en SPIFFS. Si no las hay, o no consigue conectarse, levanta la red abierta `ESP32_Config` con un servidor web en 192.168.4.1. El formulario pide el SSID y la contraseña, los guarda en SPIFFS y el dispositivo arranca ya en modo estación. El servidor de ThingsBoard, el access token y el resto de parámetros se fijan en `idf.py menuconfig`.

### 8.2. Plataforma IoT: paneles y reglas

![Panel de ThingsBoard](pruebas/evidencias_funcionamiento/tablero_thingsboard_recorte.png)

*Tablero de ThingsBoard en tiempo real con los datos de los dos paneles, las LDR y los controles del seguidor.*

El dispositivo se conecta por MQTT a ThingsBoard con su access token.

- **Telemetría** (cada `periodo_envio_s`): `ldr_si`, `ldr_sd`, `ldr_ii`, `ldr_id`, `v_movil`, `v_fijo`, `p_movil_mw`, `p_fijo_mw`, `ganancia_pct`, `err_az`, `err_el`, `az_deg`, `el_deg`, `modo`, `rssi`, `uptime_s` y `heap_libre`.
- **Atributos compartidos:** `periodo_envio_s` (1–60 s), `margen_pct` (1–50 %), `paso_max`, `fw_title` y `fw_version`. Se aplican en caliente y se piden de nuevo en cada conexión.
- **Atributos de cliente:** `current_fw_title`, `current_fw_version`, `fw_state` y `fw_error`.
- **RPC:** `getState`, `setMode` (`"auto"`, `"manual"`, `"park"`, o `true`/`false` desde un interruptor), `park`, `setAngles` (`{"az": 90, "el": 45}`), `step` (`{"eje": "az", "delta": 5}`), `setAz` y `setEl` (número de grados, para widgets) y `checkFirmware`. Las órdenes de ángulo pasan el seguidor a MANUAL.

La cadena de reglas del dispositivo guarda la telemetría (*Save Timeseries*) y, además, envía un resumen periódico a Telegram (ver apartado 8.3).

### 8.3. Telegram

La integración con Telegram se hace desde ThingsBoard, sin código en el firmware. En la cadena de reglas, después de guardar la telemetría, un nodo agrupa los mensajes y deja pasar uno cada 10 minutos (*Resumen cada 10 min*). Un script construye el texto con la potencia y la tensión de los dos paneles, la ganancia, los ángulos y el modo (*Mensaje Telegram*). Por último, un nodo REST lo envía a la API de Telegram (`sendMessage`) con el token del bot y el `chat_id` del usuario (*Envío Telegram*).

La comunicación es unidireccional: el bot solo envía el resumen y no responde a comandos.

<p align="center"><img src="pruebas/evidencias_funcionamiento/bot_telegram.png" alt="Mensaje del bot de Telegram con el resumen del seguidor" width="300"></p>

*Resumen enviado por el bot «Bot Seguidor Solar»: potencia y tensión de cada panel, ganancia, ángulos y modo.*

### 8.4. Actualización remota del firmware (OTA)

El firmware se publica como paquete OTA en ThingsBoard y el dispositivo lo descarga por HTTP directamente a la partición OTA libre, sin conexión física.

| Característica | Implementación |
| --- | --- |
| Plataforma de alojamiento del binario | ThingsBoard (paquetes OTA) |
| URL o repositorio del firmware | `http://<servidor>/api/v1/<token>/firmware?title=<título>&version=<versión>` |
| Protocolo de descarga | HTTP |
| Actualización automática periódica | Sí |
| Frecuencia u horario de comprobación | Todos los días a las 03:00 (hora local sincronizada por SNTP) |
| Actualización automática por evento | Sí: al asignar un paquete nuevo en ThingsBoard (cambio de `fw_title`/`fw_version`) y en cada conexión MQTT |
| Actualización manual por el usuario | Sí |
| Mecanismo de activación manual | Botón *Buscar actualización* del tablero de ThingsBoard (RPC `checkFirmware`) |
| Control de versiones | Se compara `fw_version` con la versión compilada (`CONFIG_FIRMWARE_VERSION`) y se informa del progreso en `fw_state` |

**Política de actualización:**

Si la versión asignada en ThingsBoard es distinta de la actual, se lanza una tarea que descarga la imagen por bloques de 4 KB, la escribe en la otra partición OTA y reinicia. Durante la descarga el Wi-Fi sale del modo de ahorro, se bloquea la bajada de frecuencia, se pausa el envío de telemetría y el seguidor deja de mover el panel. La nueva imagen arranca en estado pendiente de verificación y solo se valida cuando conecta con ThingsBoard; si no llega a conectar, el bootloader vuelve a la versión anterior (rollback).

### 8.5. Política de ahorro energético

El ESP32-S3 usa la gestión de energía de ESP-IDF con escalado dinámico de frecuencia (160 MHz en procesamiento y 40 MHz en reposo) y light sleep automático cuando todas las tareas están en espera (*tickless idle*). El Wi-Fi permanece en modo de ahorro máximo (*modem sleep*) entre envíos de telemetría y solo se activa por completo para publicar o durante una OTA. Además, cuando un servo lleva 0,8 s quieto se corta su pulso PWM, lo que reduce el consumo, evita el zumbido del SG90 y permite que el procesador entre en light sleep. Los ejes se mueven de uno en uno para no sumar los picos de corriente de los dos servos.

## 9. Limitaciones y aspectos de mejora

### 9.1. Resultados de las pruebas

Para ver si el seguidor compensa, pusimos los dos paneles al sol e hicimos dos tandas de 4 pruebas de 10 minutos cada una, y comparamos la potencia media de cada panel:

1. **Sin seguimiento:** los dos paneles quietos, juntos y con la misma orientación. Así vemos cuánto se diferencian entre ellos aunque reciban la misma luz.
2. **Con seguimiento:** el panel móvil montado en el seguidor y el fijo quieto al lado.

| Sin seguimiento | Con seguimiento |
| :---: | :---: |
| ![Prueba sin seguimiento](pruebas/evidencias_construccion/lectura_sin_sistema.jpg) | ![Prueba con seguimiento](pruebas/evidencias_construccion/lectura_con_sistema.jpg) |

| Prueba | Potencia media fijo | Potencia media móvil | Diferencia |
| --- | ---: | ---: | ---: |
| Sin seguimiento (4 × 10 min) | 16,5 mW | 17,9 mW | +8 % |
| Con seguimiento (4 × 10 min) | 10,4 mW | 11,9 mW | +14 % |

Los registros completos de las 8 pruebas están en [pruebas/mediciones_sistema](pruebas/mediciones_sistema/).

Con los dos paneles quietos, el móvil ya daba un 8 % más que el fijo, porque los paneles no son idénticos. Descontando esa diferencia, **el seguidor consigue de media un 6 % más de potencia que el panel fijo**. Las pruebas con seguimiento se hicieron otro día, bastante nublado y con menos sol que el de las pruebas sin seguimiento; por eso las potencias son más bajas en las dos columnas.

Hay que tomarlo como una primera aproximación: el resultado cambió bastante de una prueba a otra (entre un 1 % menos y un 12 % más) porque hubo nubes y la luz cambiaba mucho, y la potencia se midió con una carga fija de 100 Ω, no en el punto de máxima potencia del panel (ver la tabla siguiente).

### 9.2. Limitaciones y mejoras

| Limitación / mejora                                                                                                  | Impacto                                                           | Mejora propuesta                                                          |
| -------------------------------------------------------------------------------------------------------------------- | ----------------------------------------------------------------- | ------------------------------------------------------------------------- |
| Pocas pruebas y con nubes (8 medidas de 10 min en dos días)                                                          | La ganancia del 6 % varía mucho entre pruebas, de −1 % a +12 %    | Medir más días y a distintas horas, con sol despejado                     |
| Servos SG90 de poco par y engranajes de plástico                                                                     | Con el pulso cortado, el peso del panel puede bajar la elevación  | Servos de más par o reductora, o mantener el pulso en el eje de elevación |
| LDR sin calibrar                                                                                                     | Diferencias entre LDR desplazan el punto de equilibrio            | Calibrar cada LDR o compensar su desviación por software                  |
| Margen de parada elegido a mano                                                                                      | Un margen bajo puede hacer oscilar el panel y uno alto deja error | Ajustarlo con datos reales o hacerlo adaptativo                           |
| Potencia medida con una carga fija de 100 Ω                                                                          | No refleja la potencia máxima que daría cada panel                | Medir corriente con un sensor dedicado o variar la carga                  |
| Funciones de ampliación del anteproyecto no realizadas (lluvia, obstáculos, temperatura y humedad, buzzer y LED RGB) | Sin protección ni avisos frente a la intemperie                   | Añadir los sensores y actuadores previstos                                |
| Montaje sobre protoboard                                                                                             | Poco robusto para exteriores                                      | Placa soldada y caja estanca                                              |

## 10. Coste y dedicación reales

### 10.1. Coste en materiales

| Componente                                       | Cantidad | Origen          | Coste unitario real (€) | Importe pagado (€) | Reposición estimada (€) |
| ------------------------------------------------ | -------: | --------------- | ----------------------: | -----------------: | ----------------------: |
| Placa ESP32-S3                                   |        1 | Compra online   |                   10,00 |              10,00 |                   10,00 |
| Servomotor SG90                                  |        2 | Compra online   |                    2,50 |               5,00 |                    5,00 |
| LDR                                              |        4 | Compra online   |                    0,20 |               0,80 |                    0,80 |
| Panel solar pequeño                              |        2 | Compra online   |                    3,00 |               6,00 |                    6,00 |
| Resistencias                                     |        — | Compra online   |                       — |               1,00 |                    1,00 |
| Alimentación (USB del ordenador)                 |        1 | Material propio |                    0,00 |               0,00 |                    0,00 |
| Protoboard y cables Dupont                       |        — | Compra online   |                       — |               6,00 |                    6,00 |
| Estructura (cartón reciclado, cinta y pegamento) |        1 | Material propio |                       — |               2,00 |                    2,00 |
| **Total**                                        |          |                 |                         |           **≈ 31** |                **≈ 31** |

Los precios son aproximados, tomados como referencia de tiendas online de componentes.

### 10.2. Horas de trabajo reales (horas-persona)

| Actividad | David | Celia | Carlos | Guillermo | Total (h) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Selección de hardware | 2 | 2 | 3 | 2 | 9 |
| Montaje mecánico y electrónico | 10 | 12 | 9 | 10 | 41 |
| Sensores y servos | 8 | 4 | 6 | 5 | 23 |
| Algoritmo de seguimiento | 4 | 3 | 8 | 6 | 21 |
| ThingsBoard, Wi-Fi, OTA y Telegram | 6 | 5 | 7 | 8 | 26 |
| Pruebas, documentación y presentación | 6 | 9 | 9 | 6 | 30 |
| **Total** | **36** | **35** | **42** | **37** | **150** |

Las horas son aproximadas.

## 11. Especificar versiones de software y librería utilizadas

| Software / librería          | Versión                                         | Uso                                                        |
| ---------------------------- | ----------------------------------------------- | ---------------------------------------------------------- |
| IDE                          | VS Code + extensión ESP-IDF                     | Desarrollo, compilación y grabación                        |
| ESP-IDF                      | 6.1.1                                           | Framework del firmware (destino `esp32s3`)                 |
| `espressif/mqtt`             | 1.1.0                                           | Cliente MQTT para ThingsBoard                              |
| `espressif/cjson`            | 1.7.19~2                                        | Telemetría, atributos y RPC en JSON                        |
| ThingsBoard Cloud            | 4.4.2.1PAAS-EU (`eu.thingsboard.cloud`)         | Plataforma IoT, panel y OTA                                |
| `software_calibracion_movil` | —                                               | Calibración de los límites de los servos, guardados en NVS |

---
