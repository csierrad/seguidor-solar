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
| Componente/modelo | Fabricante | Ref. fabricante | Cantidad | Función | Proveedor |
|-------------------|------------|-----------------|----------|---------|-----------|
| ESP32-S3 (placa de desarrollo, modelo concreto no consta) | Seeit |   
ESP32-C6-DEV30P | 1 | Microcontrolador: lee sensores, controla los servos, Wi-Fi y comunicación con ThingsBoard | [RS 870-190](https://es.rs-online.com/web/p/kits-de-desarrollo-de-microcontroladores/0870190) |
| Fotorresistencia (LDR) | No consta | No consta | 4 | Detectar la dirección de la luz (superior izquierda, superior derecha, inferior izquierda e inferior derecha) | No consta |
| Panel solar | No consta | No consta | 2 | Uno móvil (con seguimiento) y otro fijo, para comparar la ganancia | No consta |
| Servomotor SG90 | No consta | No consta | 2 | Mover el panel móvil: uno para el azimut y otro para la elevación | No consta |
| Resistencia 10 kΩ | No consta | No consta | 6 | 4 como resistencia inferior del divisor de cada LDR y 2 como resistencia inferior del divisor de cada panel | No consta |
| Resistencia 33 kΩ | No consta | No consta | 2 | Resistencia superior del divisor de tensión de cada panel | No consta |
| Resistencia 100 Ω | No consta | No consta | 2 | Carga de cada panel, para calcular la potencia (P = V²/R) | No consta |
| Condensador 470–1000 µF | No consta | No consta | 1 | Estabilizar la alimentación de los servos | No consta |
| Fuente de alimentación de 5 V (≥ 2 A) | No consta | No consta | 1 | Alimentar los servos, con GND común con el ESP32 | No consta |
## 5. Arquitectura del sistema (SysML)
### 5.1. Diagrama de definición de bloques (BDD)
### 5.2. Diagrama de bloques internos (IBD)
### 5.3. Arquitectura lógica del firmware
Poner una pequeña descripción que resuma el diagrama
### 5.4. Parámetros técnicos del firmware
## 6. Diseño electrónico y conexiones
### 6.1. Circuito esquemático
Usar Cirkit Designer IDE para hacer el diagrama y explicarlo
<img width="7852" height="6323" alt="image" src="https://github.com/user-attachments/assets/2c55a917-0433-4abe-bcf4-005a65db597c" />
### 6.2. Pinout de conexiones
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
