# Seguidor Solar (Nombre provisional)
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
Desarrollar un seguidor solar económico que oriente automáticamente un panel solar hacia el sol y permita cuantificar la ganancia obtenida frente a un panel fijo. El dispositivo, puede vigilarse y controlarse a distancia desde internet, avisando a un dispositivo móvil si ocurre un problema.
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


### 5.2. Diagrama de bloques internos (IBD)

<img width="1297" height="579" alt="hudsfkjlnsdhkjlfcds" src="https://github.com/user-attachments/assets/9f432b75-9299-41da-aec9-2b21c21d455c" />

### 5.3. Arquitectura lógica del firmware



### 5.4. Parámetros técnicos del firmware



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
| ID | Caso de uso | Acción del usuario o evento | Resultado esperado | Vídeo (MM:SS) | Evidencia visual |
|----|-------------|-----------------------------|--------------------|---------------|------------------|
| 1  |             |                             |                    |               |                  |
| 1  |             |                             |                    |               |                  |
| 1  |             |                             |                    |               |                  |
| 11 |             |                             |                    |               |                  |
| 1  |             |                             |                    |               |                  |
| 1  |             |                             |                    |               |                  |
| 1  |             |                             |                    |               |                  |
| 11 |             |                             |                    |               |                  |
## 8. EVIDENCIAS sobre implementación de los retos de la asignatura
| Funcionalidad | ¿Implementado? | Descripción / evidencia |
|---------------|----------------|-------------------------|
| 1             |                |                         |
| 1             |                |                         |
| 1             |                |                         |
| 1             |                |                         |
| 1             |                |                         |
| 1             |                |                         |
| 1             |                |                         |
| 1             |                |                         |
### 8.0. Trazabilidad de los retos en el código fuente
| Funcionalidad | Implementación documentada | Evidencia |
|---------------|----------------------------|-----------|
| 1             |                            |           |
| 1             |                            |           |
| 1             |                            |           |
| 1             |                            |           |
| 1             |                            |           |
| 1             |                            |           |
| 1             |                            |           |
| 1             |                            |           |
### 8.1. Punto de acceso y configuración
[TODO: poner captura]
### 8.2. Plataforma IoT: paneles y reglas
[TODO: poner captura thingsboard]
### 8.3. Telegram
### 8.4. Actualización remota del firmware (OTA)
### 8.5. Política de ahorro energéticos
## 9. Limitaciones y aspectos de mejora
| Limitación/mejora | Impacto | Mejora propuesta |
|-------------------|---------|------------------|
| 1                 |         |                  |
| 1                 |         |                  |
| 1                 |         |                  |
| 1                 |         |                  |
| 1                 |         |                  |
| 1                 |         |                  |
| 1                 |         |                  |
| 1                 |         |                  |
## 10. Coste y dedicación reales
### 10.1. Coste en materiales
### 10.2. Horas de trabajo reales (horas-persona)
## 11. Versiones de software y librería utilizadas
## 12. IDE utilizado
