# Taller 3 — FreeRTOS: recursos compartidos, inversión de prioridad, interrupciones y colas

SEyTR 2026-27 · Máster en Robótica y Automática · UCLM

## Integrantes

- Heysser Aguilera
- Álvaro Labrada Isidro

Reparto: P2 Heysser. _(Pendiente: completar el reparto de P1, P3 y P4.)_

## Punto de partida (Taller 2)

Este proyecto parte del programa del Taller 2, que sigue en marcha sin cambios de funcionamiento: dos tareas de carga en el núcleo 0 con modos parada/turnos/inanición/corregida (`ejercicio1`), el sensor BME280 periódico (`ejercicio2`), el LED con LEDC y el pulsador (`ejercicio3`) y la comparación de `esp_timer` con el temporizador de FreeRTOS (`ejercicio4`). En el Taller 3 solo se han cambiado dos cosas de ese código:

- La prioridad de Informe (1 → 6) y de MedidaTimers (3 → 5), para dejar libre el rango 1–3 del núcleo 1 a las tareas de P2 (ver su justificación).
- Se han comentado los mensajes periódicos (contadores de carga cada segundo y resumen automático de los temporizadores) para que no ensucien la salida de las pruebas. El resumen sigue disponible con el comando `resumen`.

## Pines y montaje

| Elemento | Pin | Notas |
|---|---|---|
| LED | GPIO5 | Con resistencia a masa, se enciende con 1 |
| Pulsador | GPIO4 | A masa con pull-up externa, pulsado = 0 |
| BME280 SDA | GPIO8 | I2C, dirección 0x76 |
| BME280 SCL | GPIO9 | I2C a 100 kHz |
| Potenciómetro | GPIO1 | Reservado, no se usa |
| Consola | UART0 | USB-UART de la placa, 115200 baudios |

Placa ESP32-S3-DevKitC-1. El LED va de GPIO5 a masa a través de su resistencia, el pulsador entre GPIO4 y masa con una resistencia de pull-up a 3V3, y el BME280 se alimenta a 3V3 y se conecta por I2C a GPIO8/GPIO9. Todos los pines están definidos en `main/pines.h`.

## Compilar y grabar

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p <puerto> flash monitor
```

`sdkconfig.defaults` activa las estadísticas de FreeRTOS (`vTaskList`, `vTaskGetRunTimeStats`) y fija la tarea de servicio de temporizadores al núcleo 0.

## Estructura

- `main/main.c`: solo arranca los módulos en orden. `main/pines.h` tiene todos los pines.
- `components/ejercicio1` … `ejercicio4`: módulos del Taller 2.
- `components/Practica3_P1`: registro compartido protegido con mutex y tarea de aviso por umbral.
- `components/Practica3_P2`: prueba de inversión de prioridad.
- `components/led`, `pulsador`, `bme280` y `consola`.

## Tareas

Prioridad, núcleo y pila mínima libre tomados de la [lista de tareas](resultados/T3_P2_tareas.txt) ([captura](resultados/T3_P2_tareas.png)).

| Tarea | Prioridad | Periodo | Núcleo | Pila (B) | Mín. libre (B) | Por qué esa prioridad |
|---|:---:|---|:---:|:---:|:---:|---|
| consola | 6 | — (espera teclas) | cualquiera | 4096 | 2736 | Que responda aunque haya carga; casi siempre bloqueada |
| Informe | 6 | 1 s | 1 | 3072 | 2456 | Por encima de P2; se despierta un instante y vuelve a dormir |
| AvisoUmbral | 5 | 97 ms | 1 | 3072 | 2392 | Por encima de P2; lee el registro y vuelve a dormir |
| MedidaTimers | 5 | — (eventos) | 1 | 3072 | 2332 | Por encima de P2; trabaja poco por evento |
| Sensor | 4 | 100 ms | 0 | 3072 | 2140 | Por encima de las cargas para que no le retrasen |
| Tarea1 | 3 (2 en turnos) | 47 ms | 0 | 3072 | 2424 | Carga del Taller 2 |
| Tarea2 | 2 | 47 ms | 0 | 3072 | 2416 | Carga del Taller 2 |
| Pulsador | 3 | — (eventos) | 0 | 3072 | 2288 | Despierta con eventos y trabaja poco |
| Tarea: alta (P2) | 3 | — (aviso) | 1 | 3072 | 2348 | Prueba de inversión, ver P2 |
| Tarea: media (P2) | 2 | — (aviso) | 1 | 3072 | 2336 | Prueba de inversión, ver P2 |
| Tarea: baja (P2) | 1 | — (aviso) | 1 | 3072 | 2340 | Prueba de inversión, ver P2 |
| esp_timer (sistema) | 22 | — | 0 | 3584 | 3396 | Fijada por ESP-IDF |
| Tmr Svc (sistema) | 1 | — | 0 | 2048 | 1360 | Por defecto de FreeRTOS |

Todas las tareas propias tienen más de 2000 bytes de pila libres. Las tres de P2 salen con estado `S` porque esperan su aviso con `portMAX_DELAY`, y FreeRTOS muestra así a una tarea bloqueada sin plazo; no están suspendidas con `vTaskSuspend()`.

## Recursos y mecanismos

| Qué | Quién escribe / envía | Quién lee / recibe | Mecanismo | Por qué | Plazo |
|---|---|---|---|---|---|
| Registro de la última medida (P1) | Sensor | AvisoUmbral, consola (`p1_estado`) | Mutex | Varios campos que deben leerse juntos | 50 ms en escritura, 20 ms en lectura |
| Recurso de prueba de P2 | Tarea baja, tarea alta | — | Semáforo binario o mutex, según la prueba | Es lo que se compara en P2 | Baja: sin plazo. Alta: 1000 ms |
| Parámetros de la prueba de P2 | consola (`inv`) | Tareas de P2 | Un solo escritor | La consola escribe antes de avisar y las tareas leen después del aviso | — |
| Resultados de la prueba de P2 | Cada tarea de P2 los suyos | consola | Un solo escritor por dato | La consola los lee cuando las tres han terminado | — |
| Inicio de la prueba de P2 | consola → baja → alta y media | Tareas de P2 | Notificaciones de tarea | Encadenan el orden sin depender de tiempos | Sin plazo |
| Fin de la prueba de P2 | Cada tarea de P2 | consola | Semáforo contador (máx. 3, inicial 0) | Una señal por tarea; la consola espera las tres | 2000 ms cada una |
| Marcas de los temporizadores (T2) | Respuestas de `esp_timer` y de FreeRTOS | MedidaTimers | Cola de 32 mensajes | Las respuestas no pueden bloquearse | 0: si está llena, se cuenta la pérdida |
| Modo de carga (T2) | consola | Tarea1, Tarea2, MedidaTimers | Un solo escritor (`volatile`) | Una sola variable que solo escribe la consola | — |

_(Pendiente: filas de P3 y P4 del Taller 3.)_

**Orden de los cerrojos.** Ningún código toma un cerrojo mientras tiene otro: el registro de P1 se copia y se suelta antes de escribir nada, y en P2 la baja y la alta solo toman `cerrojo_actual`. Mientras lo tienen, solo envían notificaciones y dan `fin_prueba`, que no bloquean. Como nunca se espera un cerrojo teniendo otro, no puede haber interbloqueo. Además, ninguna tarea escribe trazas con un cerrojo propio tomado.

## Comandos de consola

| Comando | Qué hace |
|---|---|
| `h` | Lista los comandos |
| `p` / `t` / `i` / `c` | Modo de carga: parada, turnos, inanición, corregida |
| `r` | Último resumen del sensor en cada modo |
| `periodo <ms>` | Cambia el periodo de los dos temporizadores |
| `resumen` | Resumen actual de los temporizadores |
| `led <0-100>` | Brillo del LED en % |
| `tareas` | Lista de tareas (`vTaskList`) y reparto del procesador (`vTaskGetRunTimeStats`) |
| `p1_estado` | Última medida guardada en el registro de P1 |
| `inv <s\|m> [baja_ms] [media_ms]` | Prueba de inversión con semáforo (`s`) o mutex (`m`). Por defecto 100 y 200 ms; cada uno entre 1 y 300 |

## P1 — Recurso compartido

Explicar el tiempo de plazo ticks

T3_P1_sin_mutex.
El sensor realiza una lectura cada 100ms, mientras que la duración de la escritura es de 30ms (10ms x 3), por lo que el 30% del tiempo el registro está en proceso de escritura.

Durante un minuto (60000ms) el sensor realiza 60000/100 = 600 escrituras, sin embargo, la tarea aviso hace 60000/97 = 618 lecturas.
De esas 618 lecturas, el 30% coinciden con el registro a medias, por lo que hay 618 x 0.3 = 185 lecturas mezcladas

T3_P1_con_mutex.
Solo vence el plazo de lectura porque se ha definido un umbral de 20ms y la escritura dura 30ms. Si la tarea de aviso llega en los primeros 10ms de la escritura, superará el umbral establecido aumentando el contador de plazos de escritura vencidos.

Los 10ms solo suponen el 10% de cada ciclo de lectura del sensor.
De nuevo, en un minuto (60000ms) el sensor realiza 60000/100 = 600 escrituras, sin embargo, la tarea aviso hace 60000/97 = 618 lecturas.
De esas 618 lecturas, el 10% coinciden con el registro a medias, por lo que hay 618 x 0.1 = 62 plazos vencidos

El plazo de escritura no se vence porque el sensor tiene un plazo de 50ms y lo único que hace es una copia.

Tampoco aparecen mezclas gracias al mutex

## P2 — Inversión de prioridad

**Lo construido.** Tres tareas fijadas al núcleo 1 (baja 1, media 2, alta 3) en `components/Practica3_P2`. La baja y la alta comparten un recurso de prueba (un contador) protegido por un cerrojo, y la media no lo usa. Hay dos cerrojos creados al arrancar, antes que las tareas: un semáforo binario y un mutex. El semáforo se crea vacío, así que se le da una vez. El comando `inv` elige cuál se usa en cada prueba.

**El trabajo.** La baja (con el cerrojo tomado) y la media hacen trabajo de procesador: un número fijo de vueltas de un bucle `volatile`. Se calibró midiendo 100 000 vueltas en 6470 µs, es decir 15 456 vueltas por milisegundo. Con eso, `trabajo_cpu(100)` dura 98,9 ms sin interrupciones. Como el trabajo se cuenta en vueltas y no en tiempo de reloj, si a una tarea la desalojan, su trabajo se alarga ese mismo tiempo.

**El orden.** Las tres tareas existen desde el arranque y esperan una notificación:

1. La consola escribe los parámetros y avisa a la baja.
2. La baja toma el cerrojo y avisa a la alta. La alta, con más prioridad, se ejecuta enseguida: anota el instante, pide el cerrojo (plazo de 1000 ms, mayor que 300 + 300 ms) y se bloquea.
3. La baja lee su prioridad con `uxTaskPriorityGet(NULL)` y avisa a la media.
4. La baja hace su trabajo, devuelve el cerrojo y vuelve a leer su prioridad. La alta anota cuándo obtiene el cerrojo. La media anota cuándo empieza y cuándo termina.
5. Cada tarea da el semáforo contador `fin_prueba`. La consola lo toma tres veces y entonces escribe el resultado. Durante la prueba ninguna tarea escribe nada.

Las duraciones se limitan a 300 ms para que el watchdog de tareas, que vigila la tarea IDLE de cada núcleo y salta a los 5 s, no avise.

### Resultados

Registro completo: [texto](resultados/T3_P2_inversion_consola.txt) ([captura](resultados/T3_P2_inversion_consola.png)). Tiempos en ms, medidos desde que la alta pide el cerrojo.

| Prueba | Prio. baja con cerrojo | Prio. baja después | Baja con cerrojo | **Espera de la alta** | Media empieza | Media termina | Plazo vencido |
|---|:---:|:---:|:---:|:---:|:---:|:---:|:---:|
| `inv s` (baja 100, media 200) ×3 | 1 / 1 / 1 | 1 | 293,9 / 293,9 / 293,9 | **293,9 / 293,9 / 293,9** | 0,04 | 195,9 | No |
| `inv m` (baja 100, media 200) ×3 | 3 / 3 / 3 | 1 | 98,0 / 98,0 / 98,0 | **98,0 / 98,0 / 98,0** | 98,1 | 293,9 | No |
| `inv s 100 50` | 1 | 1 | 147,0 | **147,0** | 0,04 | 49,0 | No |
| `inv m 100 50` | 3 | 1 | 98,0 | **98,0** | 98,1 | 147,1 | No |

Entre repeticiones, la diferencia es menor de 0,1 ms. Los 98 ms en lugar de 100 (y 196 en lugar de 200) vienen de la calibración: `trabajo_cpu(100)` dura 98,9 ms.

### Explicación de cada espera

- **Semáforo binario (inversión).** El semáforo no tiene herencia de prioridad, así que la baja sigue con prioridad 1. Cuando la baja avisa a la media, esta (prioridad 2) la desaloja a los 0,04 ms y calcula entera. La alta espera el cálculo de la media más el trabajo de la baja: 196 + 98 = **294 ms**, y con media de 50 ms, 49 + 98 = **147 ms**. La espera de la alta crece con el cálculo de la media, una tarea que ni siquiera usa el recurso.
- **Mutex (herencia de prioridad).** Cuando la alta pide el mutex, la baja hereda su prioridad: lee 3 mientras tiene el cerrojo y vuelve a 1 al devolverlo. Con prioridad 3, la media no puede desalojarla. La alta solo espera el trabajo de la baja, **98 ms**, con media de 200 ms y con media de 50 ms. La media empieza justo después, a los 98,1 ms.
- **Qué no cambia con la herencia.** La alta sigue esperando a que la baja termine su sección crítica. La herencia no quita esa espera, pero la acota a la duración de la sección crítica. La media tampoco pierde trabajo: hace sus 196 o 49 ms igual, solo que después.

### Justificación del núcleo y las prioridades de P2

Las tres van en el núcleo 1 porque el 0 tiene las cargas del Taller 2, con ráfagas de 20 ms y en inanición sin ceder la CPU, y Tmr Svc con prioridad 1. Con prioridades 1, 2 y 3, ninguna otra tarea del núcleo 1 ni sin afinidad queda en ese rango: IDLE1 tiene 0 y AvisoUmbral, MedidaTimers, Informe y la consola van de 5 a 6, todas por encima y trabajando solo un momento cada vez. Para conseguirlo se subieron Informe (1 → 6), MedidaTimers (3 → 5) y AvisoUmbral (3 → 5).

### Lo que no llegó a funcionar / terminado después

En la primera tanda, AvisoUmbral (P1) tenía prioridad 3 en el núcleo 1, dentro del rango de P2. Se despertaba cada 97 ms y podía meterse en la prueba. Se subió a 5 y se repitieron todas las pruebas. Los resultados guardados son los de después del cambio. Por lo demás, la prueba funcionó con los dos cerrojos y los dos cálculos de la media.

## P3 — De la rutina de interrupción a la tarea

_(Pendiente de redactar.)_

## P4 — Colas

_(Pendiente de redactar.)_

## Lista de tareas y reparto del procesador

[Lista de tareas](resultados/T3_P2_tareas.txt) ([captura](resultados/T3_P2_tareas.png)), con todo el programa en marcha y la carga en parada. IDLE0 se llevó el 98 % y IDLE1 el 97 %, así que la carga es de un 2 % en el núcleo 0 y un 3 % en el 1. Las tres tareas de P2 están en el núcleo 1 con prioridades 1, 2 y 3. Pulsador sigue en el núcleo 0. _(Pendiente: repetir la captura cuando estén P3 y P4, para comprobar el núcleo del pulsador y de la guardiana.)_

## Arquitectura de la idea de proyecto

_(Pendiente: un esbozo por integrante.)_

## Fuentes y herramientas

- Guion del taller y documentación de ESP-IDF y FreeRTOS (semáforos, mutex, notificaciones de tarea).
- API del BME280 de Bosch Sensortec (`components/bme280`).
- Componentes propios de los Talleres 1 y 2.
- **Claude Code (Anthropic)**
  - comentó las trazas periódicas de `Ejercicio1.c` y `Ejercicio4.c`;
  - redactó este README a partir de los resultados medidos.
