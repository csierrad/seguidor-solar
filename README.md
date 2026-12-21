# Seguidor Solar de dos ejes con ESP32
**Sistemas Basados en Computador (SBC) · Grado en Ingeniería de Computadores**  
ETSI Sistemas Informáticos · Universidad Politécnica de Madrid
## 1. Grupo: SBC26T08
**Espacio de trabajo:** [SharePoint SBC26T08](https://upm365.sharepoint.com/sites/SBC26T08)
|Miembro|Nombre y apellidos  |
|--|--|
| 1 | David Coca Rodríguez|
| 2 | Celia Cogolludo García |
| 3 | Guillermo Gómez Ortega |
| 4 | Carlos Sierra Doncel (Jefe de grupo) |
## 2. Objetivo del proyecto
Desarrollar un seguidor solar económico que oriente automáticamente un panel solar hacia el sol y permita cuantificar la ganancia obtenida frente a un panel idéntico fijo. Un ESP32-S3 lee cuatro fotorresistencias (LDR) colocadas en cruz y separadas por paredes que hacen sombra, y mueve el panel rotándolo y elevándolo con dos servos SG90. Al mismo tiempo mide la tensión y la potencia de los dos paneles y calcula la ganancia del panel móvil respecto al fijo. Todos los datos se envían por Wi-Fi a ThingsBoard, desde donde también se puede cambiar el modo de funcionamiento, mover el panel a mano, ajustar los parámetros del seguimiento y actualizar el firmware de forma remota (OTA).
## 3. Prototipo final
<img width="1536" height="2048" alt="image" src="https://github.com/user-attachments/assets/14e12a5e-36c2-4ec9-b390-0f85d0ac9216" />

## 4. Lista de componentes (Bill of Materials, BOM)

El circuito combina seis entradas analógicas (cuatro LDR y dos paneles solares con divisor de tensión) y dos servos, alimentados a 3,3 V las LDR y a 5 V los servos según el dibujo. Todos los elementos comparten GND, y cada servo tiene su propia línea de señal (GPIO 15 y GPIO 16).

| Componente/modelo | Fabricante | Ref. fabricante | Cantidad | Función | Proveedor |
|-------------------|------------|-----------------|----------|---------|-----------|
| Sensor LDR (fotorresistencia TO-18, 50 mW) | Luna Optoelectronics | NSL-19M51 | 4 | Sensores de luz en 4 cuadrantes (SI, SD, II, ID) en ADC1 (GPIO 1, 2, 4 y 5) | [RS Online (914-6710)](https://es.rs-online.com/web/p/circuitos-integrados-de-sensores-de-luz-y-de-color/9146710) |
| Resistencia axial 10 kΩ, 0,25 W, 1 % | Vishay | RLR07C1002FSB14 | 5 | 4 para los divisores de las LDR y 1 para la rama baja del divisor del panel | [RS Online (830-7466)](https://es.rs-online.com/web/p/resistencias-de-montaje-en-orificio-pasante/8307466) |
| Resistencia axial 33 kΩ, 0,25 W, 5 % | RS PRO | 739-7572 | 1 | Rama alta (R_top) del divisor de tensión del panel solar | [RS Online (739-7572)](https://es.rs-online.com/web/p/resistencias-de-montaje-en-orificio-pasante/7397572) |
| Resistencia axial 100 Ω, 0,5 W, 5 % | RS PRO | 738-2661 | 1 | Resistencia de carga (R_carga) en paralelo con el panel solar | [RS Online (738-2661)](https://es.rs-online.com/web/p/resistencias-de-montaje-en-orificio-pasante/7382661) |
| Panel solar policristalino 6 V, 1,5 W | RS PRO | 186-0599 | 1 | Panel solar móvil (sobre los ejes) medido en ADC1 (GPIO 6) | [RS Online (186-0599)](https://es.rs-online.com/web/p/paneles-solares/1860599) |
| Mini servo 180° SG90 | Kitronik | 215-3180 | 2 | Actuadores de azimut (GPIO 15, 0–180°) y elevación (GPIO 16, 0–90°) | [RS Online (215-3180)](https://es.rs-online.com/web/p/componentes-de-movimiento-para-robots-educativos/2153180) |

## 5. Arquitectura del sistema (SysML)

### 5.1. Diagrama de definición de bloques (BDD)

<img width="1273" height="673" alt="nsdckjcsdknjdcs" src="https://github.com/user-attachments/assets/31ebceae-91dd-4923-8732-b987c49844fe" />

Descomposición del sistema en el dispositivo seguidor (ESP32-S3, sensores, servos, alimentación y firmware) y la plataforma ThingsBoard, comunicados por MQTT.

### 5.2. Diagrama de bloques internos (IBD)

<img width="1297" height="579" alt="hudsfkjlnsdhkjlfcds" src="https://github.com/user-attachments/assets/9f432b75-9299-41da-aec9-2b21c21d455c" />

Interfaces y flujos del sistema: sensores (LDR y paneles solares) y servos conectados al ESP32-S3 por ADC1 y PWM LEDC, y comunicación con ThingsBoard (MQTT/HTTP), el servidor NTP (SNTP) y el usuario (SoftAP para la configuración Wi-Fi).

### 5.3. Arquitectura lógica del firmware

<img width="1310" height="584" alt="fdgdffd" src="https://github.com/user-attachments/assets/1d72aacf-c073-41f0-8b0b-cbf49d6570e4" />


VEl firmware es un proyecto ESP-IDF dividido en componentes, cada uno con su propia tarea de FreeRTOS:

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

### 5.4. Parámetros técnicos del firmware

| Parámetro | Valor configurado | Referencia |
| :--- | :--- | :--- |
| ESP-IDF | `6.1.1` (`esp32s3`) | `sdkconfig.defaults` / `README.md` |
| Título y versión del firmware | `seguidor_solar` v`0.1.0` | `menuconfig` / `ota_manager.c` |
| Dependencias externas | `espressif/mqtt` y `espressif/cjson` | `components/cloud/idf_component.yml` |
| Frecuencia de CPU y ahorro energético | DFS `40`–`160` MHz + Light Sleep (`tickless idle`) | `sdkconfig.defaults` / `main.c` |
| Periodo de muestreo de sensores (ADC1) | `100 ms` (con sobremuestreo y media móvil) | `sensors.c` / `menuconfig` |
| Divisor de tensión y carga del panel | `33 kΩ` / `10 kΩ` (factor ×`4,3`), carga `100 Ω` | `sensors.c` / `README.md` |
| Control PWM de servos (LEDC) | `50 Hz`, resolución `14 bits` (reloj `XTAL`) | `servo.c` |
| Velocidad y límites de los servos | `60 °/s`; Azimut `0–180°`, Elevación `0–90°` | `servo.c` / `README.md` |
| Periodo y zona muerta del seguimiento | `250 ms`, zona muerta `80 mV` (histéresis 50 %), paso `0,5°`–`3°` | `tracker.c` / `README.md` |
| Umbral y retardo de aparcado nocturno | `< 200 mV` durante `5 min` (vuelta tras `60 s` de luz) | `tracker.c` / `README.md` |
| Periodo de envío de telemetría MQTT | `1–60 s` (configurable por atributo `periodo_envio_s`) | `thingsboard_client.c` |
| Sincronización horaria y chequeo OTA | `pool.ntp.org` (`CET-1CEST`), diario a las `03:00` | `sntp_service.c` |
| Búfer de escritura OTA | `4096 bytes` (con validación *anti-rollback*) | `ota_manager.c` / `sdkconfig.defaults` |
| Flash y particiones | `4 MB` (`storage` SPIFFS + `ota_0`/`ota_1`) | `sdkconfig.defaults` / `partitions.csv` |

## 6. Diseño electrónico y conexiones

### 6.1. Circuito esquemático

<img width="7852" height="6323" alt="image" src="https://github.com/user-attachments/assets/2c55a917-0433-4abe-bcf4-005a65db597c" />

**Herramienta:** Cirkit Designer IDE

El circuito combina seis entradas analógicas (cuatro LDR y dos paneles solares con divisor de tensión) y dos servos, alimentados a 3,3 V las LDR y a 5 V los servos según el dibujo. Todos los elementos comparten GND, y cada servo tiene su propia línea de señal (GPIO 15 y GPIO 16).
### 6.2. Pinout de conexiones
| Pin ESP32 | Componente(s) | Pin periférico | Señal / función |
|-----------|---------------|----------------|-----------------|
| GPIO1 | LDR superior izquierda (SI) | Salida del divisor (LDR + 10 kΩ a GND) | Entrada analógica (ADC1 canal 0): luz arriba a la izquierda |
| GPIO2 | LDR superior derecha (SD) | Salida del divisor (LDR + 10 kΩ a GND) | Entrada analógica (ADC1 canal 1): luz arriba a la derecha |
| GPIO4 | LDR inferior izquierda (II) | Salida del divisor (LDR + 10 kΩ a GND) | Entrada analógica (ADC1 canal 3): luz abajo a la izquierda |
| GPIO5 | LDR inferior derecha (ID) | Salida del divisor (LDR + 10 kΩ a GND) | Entrada analógica (ADC1 canal 4): luz abajo a la derecha |
| GPIO6 | Panel solar móvil | Salida del divisor (33 kΩ / 10 kΩ) | Entrada analógica (ADC1 canal 5): tensión del panel móvil |
| GPIO7 | Panel solar fijo | Salida del divisor (33 kΩ / 10 kΩ) | Entrada analógica (ADC1 canal 6): tensión del panel fijo |
| GPIO15 | Servo de azimut | Señal | PWM a 50 Hz: giro izquierda/derecha |
| GPIO16 | Servo de elevación | Señal | PWM a 50 Hz: inclinación arriba/abajo |
| 3V3 | Las 4 LDR | Terminal de alimentación de la LDR | Alimentación a 3,3 V |
| 5V | Servos de azimut y elevación | V+ (alimentación) | Alimentación a 5 V desde el pin 5V de la placa, según el esquema |
| GND | Todos: LDR (vía 10 kΩ), paneles, cargas de 100 Ω, resistencias de 10 kΩ y servos | GND | Masa común |

## 7. Casos de uso y vídeos demostrativos
[link del video en sharepoint]
## 7. Casos de uso y vídeos demostrativos

**🎬 Vídeo general del proyecto en SharePoint:** `[PENDIENTE: URL del vídeo]`

| ID | Caso de uso | Acción del usuario o evento | Resultado esperado | Vídeo (MM:SS) | Evidencia visual |
| --- | --- | --- | --- | :---: | --- |
| CU-01 | Configurar el Wi-Fi | Conectarse a la red `ESP32_Config` y abrir 192.168.4.1 | Se guardan las credenciales en SPIFFS y el dispositivo se conecta a la red | `[PENDIENTE]` | `[PENDIENTE]` |
| CU-02 | Seguir la luz | El sol (o una linterna) se desplaza | El panel corrige un eje cada vez hasta quedar dentro del margen | `[PENDIENTE]` | `[PENDIENTE]` |
| CU-03 | Comparar paneles | El dispositivo envía telemetría | El panel de ThingsBoard muestra tensión, potencia y ganancia de los dos paneles | `[PENDIENTE]` | `[PENDIENTE]` |
| CU-04 | Controlar el panel a mano | Cambiar el modo o los ángulos desde ThingsBoard (`setMode`, `setAz`, `setEl`, `step`) | El panel pasa a MANUAL y va a la posición pedida | `[PENDIENTE]` | `[PENDIENTE]` |
| CU-05 | Ajustar el seguimiento | Cambiar `margen_pct`, `paso_max` o `periodo_envio_s` en ThingsBoard | El dispositivo aplica el nuevo valor sin reiniciar | `[PENDIENTE]` | `[PENDIENTE]` |
| CU-06 | Aparcar de noche | La luz media baja de 200 mV durante 5 min | El panel aparca y vuelve a AUTO al haber luz durante 60 s | `[PENDIENTE]` | `[PENDIENTE]` |
| CU-07 | Actualizar el firmware | Asignar un nuevo paquete de firmware en ThingsBoard o enviar `checkFirmware` | El dispositivo descarga la imagen, reinicia y la valida | `[PENDIENTE]` | `[PENDIENTE]` |

| Funcionalidad                                              | ¿Implementado? | Descripción / evidencia                                                                                   |
| ---------------------------------------------------------- | :------------: | --------------------------------------------------------------------------------------------------------- |
| Sensores                                                   |       Sí       | 4 LDR y medida de tensión de 2 paneles por ADC1 calibrado en mV (CU-02, CU-03)                            |
| Actuadores                                                 |       Sí       | 2 servos SG90 en azimut y elevación (CU-02, CU-04)                                                        |
| Plataforma IoT                                             |       Sí       | ThingsBoard por MQTT: telemetría, atributos compartidos y RPC (CU-03, CU-04, CU-05)                       |
| ↳ Paneles de monitorización de datos                       |       Sí       | Panel con LDR, ángulos, tensión, potencia y ganancia, y controles de modo y ángulo (CU-03, CU-04)         |
| ↳ Alarmas y reglas                                         |       No       | No implementado                                                                                           |
| Punto de acceso para configurar Wi-Fi y/u otros parámetros |       Sí       | Red `ESP32_Config` con portal web para SSID y contraseña, guardados en SPIFFS (CU-01)                     |
| Telegram unidireccional                                    |       Si       | Envío de parámetros periodicamente a un bot de telegram                                                   |
| Telegram bidireccional                                     |       No       | No implementado                                                                                           |
| Bluetooth                                                  |      No*       | No se usa                                                                                                 |
| Actualización remota de firmware (OTA)                     |       Sí       | Desde ThingsBoard, con comprobación diaria, por cambio de atributo y por RPC, y con rollback (CU-07)      |
| Estrategias de ahorro de consumo                           |       Sí       | DFS y light sleep automático, Wi-Fi en modem sleep entre envíos y corte del pulso de los servos en reposo |

### 8.0. Trazabilidad de los retos en el código fuente

| Funcionalidad    | Implementación documentada                                                                                                                                                                                                                                                     | Evidencia           |
| ---------------- | ------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------ | ------------------- |
| Sensores         | [sensors.c](components/sensors/sensors.c), [Kconfig](components/sensors/Kconfig)                                                                                                                                                                                               | CU-02, CU-03        |
| Actuadores       | [servo.c](components/actuators/servo.c), [Kconfig](components/actuators/Kconfig)                                                                                                                                                                                               | CU-02, CU-04        |
| Seguimiento      | [tracker.c](components/tracker/tracker.c), [Kconfig](components/tracker/Kconfig)                                                                                                                                                                                               | CU-02, CU-06        |
| IoT              | [thingsboard_client.c](components/cloud/thingsboard_client.c), [system_state.c](components/app_state/system_state.c)                                                                                                                                                           | CU-03, CU-04, CU-05 |
| Paneles y reglas | Configuración externa de ThingsBoard `[PENDIENTE: exportar el JSON del panel]`                                                                                                                                                                                                 | CU-03               |
| Access Point     | [wifi_softap_conection.c](components/connectivity/wifi_softap_conection.c), [web_server.c](components/connectivity/web_server.c), [wifi_config_storage.c](components/connectivity/wifi_config_storage.c), [wifi_sta_conection.c](components/connectivity/wifi_sta_conection.c) | CU-01               |
| OTA              | [ota_manager.c](components/cloud/ota_manager.c), [sntp_service.c](components/cloud/sntp_service.c), [partitions.csv](partitions.csv)                                                                                                                                           | CU-07               |
| Bajo consumo     | [main.c](main/main.c), [thingsboard_client.c](components/cloud/thingsboard_client.c), [servo.c](components/actuators/servo.c)                                                                                                                                                  | —     

### 8.1. Punto de acceso y configuración
[TODO: poner captura]
### 8.2. Plataforma IoT: paneles y reglas
[TODO: poner captura thingsboard]
### 8.3. Telegram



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
| Mecanismo de activación manual | ThingsBoard, RPC `checkFirmware` |
| Control de versiones | Se compara `fw_version` con la versión compilada (`CONFIG_FIRMWARE_VERSION`) y se informa del progreso en `fw_state` |

**Política de actualización:**

Si la versión asignada en ThingsBoard es distinta de la actual, se lanza una tarea que descarga la imagen por bloques de 4 KB, la escribe en la otra partición OTA y reinicia. Durante la descarga el Wi-Fi sale del modo de ahorro, se bloquea la bajada de frecuencia, se pausa el envío de telemetría y el seguidor deja de mover el panel. La nueva imagen arranca en estado pendiente de verificación y solo se valida cuando conecta con ThingsBoard; si no llega a conectar, el bootloader vuelve a la versión anterior (rollback).

- [Implementación de la actualización OTA](components/cloud/ota_manager.c)
- Vídeo demostrativo de actualización OTA: `[PENDIENTE: URL]` — `[PENDIENTE: MM:SS]`

### 8.5. Política de ahorro energéticos

El ESP32-S3 usa la gestión de energía de ESP-IDF con escalado dinámico de frecuencia (160 MHz en procesamiento y 40 MHz en reposo) y light sleep automático cuando todas las tareas están en espera (*tickless idle*). El Wi-Fi permanece en modo de ahorro máximo (*modem sleep*) entre envíos de telemetría y solo se activa por completo para publicar o durante una OTA. Además, cuando un servo lleva 0,8 s quieto se corta su pulso PWM, lo que reduce el consumo, evita el zumbido del SG90 y permite que el procesador entre en light sleep. Los ejes se mueven de uno en uno para no sumar los picos de corriente de los dos servos.

## 9. Limitaciones y aspectos de mejora

### 9.1. Resultados de las pruebas

Para ver si el seguidor compensa, pusimos los dos paneles al sol e hicimos dos tandas de 4 pruebas de 10 minutos cada una, y comparamos la potencia media de cada panel:

1. **Sin seguimiento:** los dos paneles quietos, juntos y con la misma orientación. Así vemos cuánto se diferencian entre ellos aunque reciban la misma luz.
2. **Con seguimiento:** el panel móvil montado en el seguidor y el fijo quieto al lado.

| Sin seguimiento | Con seguimiento |
| :---: | :---: |
| ![Prueba sin seguimiento](imagenes_presentacion_memoria/lectura_sin_sistema.jpg) | ![Prueba con seguimiento](imagenes_presentacion_memoria/lectura_con_sistema.jpg) |

| Prueba | Potencia media fijo | Potencia media móvil | Diferencia |
| --- | ---: | ---: | ---: |
| Sin seguimiento (4 × 10 min) | 16,5 mW | 17,9 mW | +8 % |
| Con seguimiento (4 × 10 min) | 10,4 mW | 11,9 mW | +14 % |

Con los dos paneles quietos, el móvil ya daba un 8 % más que el fijo, porque los paneles no son idénticos. Descontando esa diferencia, **el seguidor consigue de media un 6 % más de potencia que el panel fijo**. Las pruebas con seguimiento se hicieron otro día, bastante nublado y con menos sol que el de las pruebas sin seguimiento; por eso las potencias son más bajas en las dos columnas.

Hay que tomarlo como una primera aproximación: el resultado cambió bastante de una prueba a otra (entre un 1 % menos y un 12 % más) porque hubo nubes y la luz cambiaba mucho, y se midió con el panel casi en vacío (ver la tabla siguiente).

### 9.2. Limitaciones y mejoras

| Limitación/mejora | Impacto | Mejora propuesta |
|-------------------|---------|------------------|
| Funciones de ampliación del anteproyecto no realizadas (sensores de lluvia, de obstáculos y de temperatura y humedad, zumbador y LED RGB) | Sin protección ni avisos frente a la intemperie (lluvia, objetos que tapen el panel, cambios de clima) y sin indicación local de alertas ni del modo: todo se ve solo de forma remota, en ThingsBoard | Añadir los sensores y actuadores previstos: aparcar el panel y avisar al detectar lluvia, un zumbador para las alertas y un LED RGB que indique el modo (automático, manual o aparcado) |
| Estructura de cartón y montaje sobre protoboard | Poca resistencia mecánica y a la humedad, y poco robusto para exteriores | Rehacer la estructura con un material más resistente (plástico, madera tratada o metal), con placa soldada y caja estanca |
| La página de configuración Wi-Fi no es un archivo HTML propio: está incrustada como texto en el código C | Para cambiar su diseño o su contenido hay que modificar el código y volver a compilar y flashear. Además, solo permite introducir el SSID y la contraseña | Pasar la página a archivos HTML en la partición SPIFFS, que ya existe, y servirlos desde el servidor web. Así se podría editar sin recompilar y ampliar con más ajustes |
| Comunicaciones sin cifrar (MQTT y OTA por HTTP, punto de acceso abierto) | Credenciales y firmware expuestos en la red | Usar MQTTS y HTTPS, y proteger el punto de acceso con contraseña |
| Servos SG90 de poco par y engranajes de plástico | Con el pulso cortado en reposo, el peso del panel puede bajar la elevación | Servos de más par o con reductora, o mantener el pulso en el eje de elevación |
| LDR sin emparejar | Las diferencias entre LDR desplazan el punto de equilibrio | Calibrar cada LDR o compensar su desviación por software |
| Zona muerta fija (80 mV por defecto, ajustable desde ThingsBoard) | Una zona muerta pequeña puede hacer oscilar el panel y una grande deja error de seguimiento | Ajustarla con datos reales o hacerla adaptativa |
| Potencia medida con una carga fija de 100 Ω | No refleja la potencia máxima que daría cada panel | Medir la corriente con un sensor dedicado o variar la carga |
| Pocas pruebas y con nubes (8 medidas de 10 min en dos días) | La ganancia varía mucho entre pruebas, de −1 % a +12 % | Medir más días y a distintas horas, con sol despejado |
| Sin alarmas ni avisos por Telegram | Nadie recibe avisos automáticos de lo que ocurre en el sistema: hay que mirar el panel de ThingsBoard para enterarse | Crear alarmas en ThingsBoard que envíen avisos a un bot de Telegram y, más adelante, permitir controlar el seguidor desde el propio bot |

## 10. Coste y dedicación reales

### 10.1. Coste en materiales

| Componente | Cantidad | Origen | Coste unitario real (€) | Importe pagado (€) |
| :--- | :---: | :--- | ---: | ---: |
| Sensor LDR (Luna Optoelectronics `NSL-19M51`) | 4 | Inventario SBC | 1,19 € | 0 € |
| Resistencia axial 10 kΩ, 0,25 W, 1 % (Vishay `RLR07C1002FSB14`) | 5 | Inventario SBC | 1,70 € | 0 € |
| Resistencia axial 33 kΩ, 0,25 W, 5 % (RS PRO `739-7572`) | 1 | Inventario SBC | 0,01 € | 0 € |
| Resistencia axial 100 Ω, 0,5 W, 5 % (RS PRO `738-2661`) | 1 | Inventario SBC | 0,03 € | 0 € |
| Panel solar policristalino 6 V, 1,5 W (RS PRO `186-0599`) | 1 | Inventario SBC | 17,65 € (sin IVA) | 0 € |
| Mini servo 180° SG90 (Kitronik `215-3180`) | 2 | Inventario SBC | 4,85 € | 0 € |
| **Total** | **14** | | **40,65 €** | **0 €** |

### 10.2. Horas de trabajo reales (horas-persona)

| Actividad | David | Celia | Carlos | Guillermo | Total (h) |
| --- | ---: | ---: | ---: | ---: | ---: |
| Selección de hardware | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` |
| Montaje mecánico y electrónico | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` |
| Sensores y servos | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` |
| Algoritmo de seguimiento | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` |
| ThingsBoard, Wi-Fi y OTA | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` |
| Pruebas, documentación y presentación | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` | `[PENDIENTE]` |
| **Total** | | | | | **`[PENDIENTE]`** |


## 11. Versiones de software y librería utilizadas

| Software / librería | Versión | Uso en el proyecto | Dónde consta |
|---------------------|---------|--------------------|--------------|
| ESP-IDF | 6.1.1 | Framework y SDK del ESP32-S3: FreeRTOS, Wi-Fi, ADC, LEDC (PWM), SPIFFS, NVS, servidor y cliente HTTP, OTA y gestión de energía | `dependencies.lock` y README de la carpeta |
| Chip objetivo | esp32s3 | Placa para la que se compila el firmware | `sdkconfig.defaults` y `dependencies.lock` |
| espressif/mqtt | 1.1.0 | Cliente MQTT para hablar con ThingsBoard | `dependencies.lock`; se usa en `thingsboard_client.c` |
| espressif/cjson | 1.7.19~2 | Creación y lectura de JSON (telemetría, atributos y RPC) | `dependencies.lock`; se usa en `thingsboard_client.c` |
| nopnop2002/ssd1306 | commit `fbf73ef` (GitHub) | Librería de la pantalla OLED. Está declarada, pero ningún archivo de código la usa | `main/idf_component.yml` y `dependencies.lock` |
| CMake | No consta (mínima exigida: 3.22) | Sistema de compilación del proyecto | `CMakeLists.txt` |
| ThingsBoard | No consta | Plataforma en la nube; el servidor por defecto es `eu.thingsboard.cloud` | `components/cloud/Kconfig` |
| FreeRTOS | Incluido en ESP-IDF; su versión propia no consta | Tareas y mutex del firmware | Código |
| Compilador (toolchain) e `idf.py` | No consta | — | — |
