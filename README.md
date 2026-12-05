# Taller 3 — FreeRTOS: recursos compartidos, inversión de prioridad, interrupciones y colas

SEyTR 2026-27 · Máster en Robótica y Automática · UCLM

## Integrantes

- Heysser Aguilera
- Álvaro Labrada Isidro

Reparto: P1 y P4 Álvaro; P2 y P3 Heysser; integración y documentación conjunta.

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
- `components/cola`: cola de sucesos, tarea guardiana y comando de cuentas (`P4`).
- `components/led`, `pulsador`, `bme280` y `consola`.

## Tareas

| Tarea | Prio. | Periodo | Núcleo | Pila asignada (B) | Pila libre (B) | Razón de la prioridad |
|---|---:|---|---:|---:|---:|---|
| `Pulsador` | 7 | Evento (ISR) | 0 | 3072 | 2312 | Por encima de todas las del núcleo 0 (y consola) para mínima latencia en P3 |
| `consola` | 6 | 20 ms | -1 | 4096 | 2924 | Por encima de cargas, sensor y guardiana para responder siempre al usuario |
| `Informe` | 6 | 1000 ms | 1 | 3072 | 2452 | Por encima del rango 1–3 de P2 y fuera del núcleo 0 (como en T2) |
| `MedidaTimers` | 5 | Evento (10 ms) | 1 | 3072 | 2332 | Por encima del rango 1–3 de P2; ráfagas mínimas en núcleo 1 |
| `AvisoUmbral` | 5 | 97 ms | 1 | 3072 | 2376 | Lectura rápida cada 97 ms, por encima del rango 1–3 de P2 |
| `Guardiana` | 4 | Evento (cola) | 1 | 3072 | 2044 | En núcleo 1 para seguir imprimiendo en inanición y por encima de P2 (1–3) |
| `Sensor` | 4 | 100 ms | 0 | 3072 | 1644 | Por encima de las tareas de carga del núcleo 0 para cumplir su periodo |
| `Tarea1` | 3 | Continuo / 27 ms | 0 | 3072 | 2420 | Carga principal de T2 en núcleo 0 (baja a 2 en modo turnos) |
| `Tarea: alta` | 3 | Demanda (`inv`) | 1 | 3072 | 2368 | Tarea alta de P2; sin otras tareas del núcleo 1 en el rango 1–3 |
| `Tarea2` | 2 | 27 ms | 0 | 3072 | 2428 | Segunda tarea de carga de T2 en núcleo 0 |
| `Tarea: media` | 2 | Demanda (`inv`) | 1 | 3072 | 2376 | Tarea media de P2 en núcleo 1 |
| `Tarea: baja` | 1 | Demanda (`inv`) | 1 | 3072 | 2368 | Tarea baja de P2 en núcleo 1 |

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

| Aviso del pulsador (P3) | ISR del pulsador | Pulsador | Semáforo binario `aviso` | Aviso de la ISR a la tarea, sustituye a la cola del Taller 2 | Tarea: sin plazo |
| Instante del flanco (P3) | ISR del pulsador | Pulsador | Un solo escritor, 32 bits | Se escribe y se lee en una instrucción; la ISR solo lo escribe con el semáforo vacío | — |
| Estadísticas de latencia (P3) | Pulsador; consola (`lat_reset`) | consola (`lat`) | Mutex `mutex_lat` | Cuatro valores que se leen y se ponen a cero juntos | Sin plazo |
| Contador de flancos (P3) | ISR del pulsador | consola (`flancos`) | Un solo escritor | La consola guarda el valor base en vez de escribir el contador | — |

| Sucesos del sensor y pulsador (P4) | Sensor, ISR del pulsador | Guardiana | Cola de 16 mensajes (`estructura_cola_t`: tipo, dato, instante) | Varios productores (uno desde ISR) hacia una tarea dueña de la consola; longitud 16 para absorber una ráfaga de rebotes mientras la guardiana imprime (~5 ms/línea) | Sensor: 0 (descarta y cuenta). ISR: no espera (descarta y cuenta). Guardiana: sin plazo |
| Contadores de envíos, fallos y ocupación (P4) | Sensor / ISR / Guardiana (cada uno los suyos) | consola (`cola`) | Un solo escritor | Cada contador solo lo modifica un origen o la guardiana; la consola solo los lee | — |

**Orden de los cerrojos.** Ningún código toma un cerrojo mientras tiene otro: el registro de P1 se copia y se suelta antes de escribir nada, en P2 la baja y la alta solo toman `cerrojo_actual`, y en P3 `mutex_lat` solo protege la actualización o la copia de las estadísticas. Mientras lo tienen, solo envían notificaciones y dan `fin_prueba`, que no bloquean. Como nunca se espera un cerrojo teniendo otro, no puede haber interbloqueo. Además, ninguna tarea escribe trazas con un cerrojo propio tomado.

## Comandos de consola

| Comando | Qué hace |
|---|---|
| `h` | Lista los comandos |
| `p` / `t` / `i` / `c` | Modo de carga: parada, turnos, inanición, corregida |
| `r` | Último resumen del sensor en cada modo |
| `periodo <ms>` | Cambia el periodo de los dos temporizadores |
| `resumen` | Resumen actual de los temporizadores |
| `led <0-100>` | Brillo del LED en % |
| `lat` / `lat_reset` | Latencia ISR → tarea (mín., media, máx.) y su puesta a cero |
| `flancos` / `flancos0` | Flancos vistos por la ISR y su puesta a cero |
| `tareas` | Lista de tareas (`vTaskList`) y reparto del procesador (`vTaskGetRunTimeStats`) |
| `p1_estado` | Última medida guardada en el registro de P1 |
| `inv <s\|m> [baja_ms] [media_ms]` | Prueba de inversión con semáforo (`s`) o mutex (`m`). Por defecto 100 y 200 ms; cada uno entre 1 y 300 |
| `p1_mutex <0\|1>` | Desactiva (`0`) o activa (`1`) el mutex del registro de P1 |
| `p1_espera <0-25>` | Fija la espera entre campos en ms para el modo de prueba de P1 |
| `p1_cuentas` / `p1_reset` | Muestra y pone a cero las lecturas mezcladas y plazos vencidos de P1 |
| `cola` | Muestra envíos, fallos, recibidos, longitud y ocupación máxima de la cola de P4 |

## P1 — Recurso compartido

**Lo construido.** La última medida del sensor pasa a ser un recurso compartido privado en `components/Practica3_P1` (`s_registro`), con cuatro campos (`temp`, `pres`, `hum`, `instante`) más un número de secuencia por campo (`seq_*`) y un mutex (`s_mutex`) creado con `xSemaphoreCreateMutex()` en `run_Practica3_p1()`, antes de arrancar la tarea del sensor. Solo se accede mediante `registro_escribir()` (desde `Sensor`, periodo 100 ms) y `registro_leer()` (desde `AvisoUmbral`, periodo fijo de 97 ms con `vTaskDelayUntil()`, y el comando `p1_estado`). Ambas funciones copian el modo (`s_usar_mutex`) al empezar para que un cambio a mitad de operación nunca deje el mutex tomado ni devuelva uno no tomado, y lo devuelven con `xSemaphoreGive()` sin `return` intermedios.

Se usa un mutex y no una sección crítica porque la escritura (con `vTaskDelay()` en el modo de prueba) puede bloquear la tarea, y dentro de una sección crítica no se puede bloquear ni conviene desactivar interrupciones para proteger copias entre tareas. Los periodos de `Sensor` (100 ms) y `AvisoUmbral` (97 ms) son primos entre sí ($\text{mcd} = 1$) para barrer todo el ciclo de escritura y no caer siempre en los mismos puntos.

**Elección de plazos del mutex.** Se fijó **50 ms** en escritura (la mitad del periodo de 100 ms de `Sensor`): si venciera, descarta esa medida y guarda la siguiente sin perder su periodo. Para los lectores (`AvisoUmbral` y `p1_estado`) se fijó **20 ms**: copiar la estructura tarda menos de 1 µs, así que 20 ms da margen de sobra en uso normal sin comprometer el ciclo de 97 ms, permite que `AvisoUmbral` lo reintente en la vuelta siguiente (y `p1_estado` informe del error) y hace posible provocar plazos vencidos con escrituras de 30 ms.

### Resultados (1 minuto por caso)

| Caso | Modo | Espera / campo (total) | Lecturas mezcladas | Plazos vencidos (esc. / lec.) | Registro |
|---|---|---:|---:|---:|---|
| Normal | Con mutex | 0 ms (0 ms) | 0 | 0 / 0 | [texto](resultados/T3_P1_normal.txt) ([captura](resultados/T3_P1_normal.png)) |
| Sin mutex | Sin mutex | 10 ms (30 ms) | **184** | 0 / 0 | [texto](resultados/T3_P1_sin_mutex.txt) ([captura](resultados/T3_P1_sin_mutex.png)) |
| Con mutex | Con mutex | 10 ms (30 ms) | **0** | 0 / **57** | [texto](resultados/T3_P1_con_mutex.txt) ([captura](resultados/T3_P1_con_mutex.png)) |

- **Sin mutex (espera 10 ms):** cada escritura dura $3 \times 10 = 30\text{ ms}$ dentro de un ciclo de $100\text{ ms}$ (el 30 % del tiempo a medio escribir). En 60 s, `AvisoUmbral` lee $\frac{60\,000}{97} \approx 618$ veces, por lo que caben esperar $618 \times 0{,}30 \approx \mathbf{185}$ lecturas mezcladas; se midieron **184**.
- **Con mutex (espera 10 ms):** las mezclas bajan a **0**. Solo vencen los plazos de lectura de `AvisoUmbral` (plazo de 20 ms frente a escritura de 30 ms): vence si llega en los primeros $30 - 20 = 10\text{ ms}$ de la escritura (10 % del ciclo), lo que en ~58,4 s de medida da $\frac{58\,400}{97} \times 0{,}10 \approx \mathbf{60}$ esperados frente a **57** medidos. Los plazos de escritura quedan en **0** porque `Sensor` tiene 50 ms de plazo y el lector solo retiene el mutex microsegundos para copiar.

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

La ISR del pulsador (`components/ejercicio3/Ejercicio3.c`) ya no usa la cola del Taller 2: avisa a la tarea con un semáforo binario y sale con `portYIELD_FROM_ISR`. Si el semáforo está vacío, guarda antes el instante del flanco en 32 bits; si no, es un rebote de un aviso que la tarea aún no ha recogido y no lo toca. La tarea toma el semáforo sin plazo, lee primero el instante y después su reloj, y la resta es la latencia. Si el semáforo ya estaba dado antes de tomarlo, la tarea estaba ocupada y esa muestra no cuenta. Después aplica el mismo antirrebote que antes. El comando `led` ahora cambia el brillo directamente, ya que no hay cola.

La tarea va en el núcleo 0, que es donde se instala la ISR desde `app_main`, con prioridad 7: por encima de Tarea1 (3 en inanición), Sensor (4) y la consola (6, sin afinidad).

**Resultados** ([registro](resultados/T3_P3_latencia.txt), [captura](resultados/T3_P3_latencia.png)):

| Carga | Pulsaciones | Flancos | Latencia mín. / media / máx. |
|---|:---:|:---:|:---:|
| Parada | 10 | 16 | 13 / 13 / 16 µs |
| Inanición | 11 | 19 | 13 / 13 / 17 µs |

La latencia es unas 75 veces menor que el tick (1 ms), porque `portYIELD_FROM_ISR` pasa a la tarea al salir de la ISR sin esperar al siguiente tick. Con inanición apenas cambia: Tarea1 tiene prioridad 3 y la tarea del pulsador la desaloja nada más llegar el aviso. La alargarían quitar `portYIELD_FROM_ISR` (hasta un tick más), poner la tarea en el otro núcleo (aviso entre núcleos) o una tarea más prioritaria o una sección crítica en el núcleo 0. Hay más flancos que pulsaciones por los rebotes, y el LED cambia una vez por pulsación. Tras `flancos0` el contador queda en 0 y el programa sigue funcionando.

**Protección del contador de flancos.** Solo lo escribe la ISR. La consola no lo pone a cero: guarda su valor en `flancos_base` y muestra la diferencia. Si la consola lo pusiera a cero, un flanco que llegase entre su lectura y la escritura se perdería; con un solo escritor eso no puede pasar y no hace falta sección crítica.

**Lo que no llegó a funcionar / terminado después.** Nada pendiente. En una primera versión el antirrebote estaba dentro de la condición de tarea no ocupada, lo que habría perdido pulsaciones; se corrigió al revisar el código, antes de probarlo en la placa.

## P4 — Colas

**Lo construido.** La cola y la tarea `Guardiana` están en `components/cola`. Cada mensaje (`estructura_cola_t`) lleva el tipo de suceso (medida, error del sensor o flanco), un dato (número de medida, error o flanco) y el instante de `esp_timer_get_time()` tomado al producirse el suceso. La cola se crea antes que la guardiana, el sensor y el pulsador. `Guardiana` espera en `xQueueReceive()` sin plazo, cuenta los recibidos, mide la ocupación nada más sacar el mensaje (`uxQueueMessagesWaiting(s_cola) + 1`, acotada a 16) y es la única que escribe los sucesos en consola. El sensor envía con `xQueueSend()` y la ISR del pulsador da el semáforo de P3 y envía el flanco con `xQueueSendFromISR()` compartiendo la misma variable `despertada` y llamando una sola vez a `portYIELD_FROM_ISR(despertada)`.

**Prioridad y núcleo de la guardiana.** `Guardiana` va fijada al núcleo 1 con prioridad 4. En el núcleo 1 sigue escribiendo durante el modo inanición (que satura el núcleo 0) y los ~5 ms que tarda en imprimir cada línea a 115 200 baudios no frenan al sensor ni al pulsador, que corren en el núcleo 0. Su prioridad 4 queda por encima de las tareas de P2 (1–3) sin meterse en su rango y por debajo de la consola (6).

**Política de cola llena.** La tarea del sensor envía con plazo `0` (`xQueueSend`) para no retrasar su periodo de 100 ms si la cola se llena: descarta el aviso de consola y suma el fallo en `s_sensor_fallidos` (la medida ya queda en el registro de P1). La ISR del pulsador tampoco puede esperar (`xQueueSendFromISR`): si la cola está llena, descarta el mensaje y lo cuenta en `s_pulsador_fallidos`.

**Longitud y resultados** ([registro](resultados/T3_P4_cola.txt), [captura](resultados/T3_P4_cola.png)):

| Origen | Envíos | Fallidos | Recibidos (en cola) | Longitud / Ocupación máx. |
|---|---:|---:|---:|---:|
| Sensor | 617 | 0 | — | — |
| Pulsador (ISR) | 41 | 0 | — | — |
| **Total** | **658** | **0** | **658 (0)** | **16 / 4** |

El sensor envía cada 100 ms y la guardiana imprime en ~5 ms (~200 msg/s), por lo que en reposo no se acumulan mensajes. Se eligió longitud `16` para absorber sin pérdidas una ráfaga de rebotes del pulsador junto con una medida del sensor. En un minuto entraron $617 + 41 = 658$ mensajes y la guardiana recibió exactamente los `658` (con `0` en cola y `0` fallidos). La ocupación máxima llegó a `4` al coincidir varios flancos de rebote seguidos mientras `Guardiana` imprimía los mensajes anteriores, muy por debajo del límite de `16`.


## Lista de tareas y reparto del procesador

[Lista de tareas](resultados/T3_integracion_tareas.txt) ([captura](resultados/T3_integracion_tareas.png)), con todo el programa en marcha (P1–P4) y la carga en parada. `IDLE0` obtuvo un 97 % y `IDLE1` un 98 %, lo que supone una carga del **3 % en el núcleo 0** y del **2 % en el núcleo 1** (todas las tareas propias por debajo del 1 %).

Se comprueba que:
- Las tres tareas de P2 (`Tarea: baja`, `media`, `alta`) están fijadas al **núcleo 1** con prioridades **1, 2 y 3** (en estado `S` esperando notificación sin plazo), sin ninguna otra tarea del núcleo 1 en ese rango (`Guardiana` en 4, `AvisoUmbral` y `MedidaTimers` en 5, `Informe` y `consola` en 6).
- `Pulsador` está fijada al **núcleo 0** (el de su ISR) con prioridad **7**, por encima de `Sensor` (4), `Tarea1` (3), `Tarea2` (2), `Tmr Svc` (1) y `consola` (6).
- `Guardiana` está fijada al **núcleo 1** con prioridad **4**, aislada de la carga del núcleo 0.
- Todas las tareas propias conservan amplio margen de pila libre (entre `1644 B` en `Sensor` y `2924 B` en `consola`), lejos del desbordamiento.

## Fuentes y herramientas

- Guion del taller y documentación de ESP-IDF y FreeRTOS (semáforos, mutex, notificaciones de tarea, secciones críticas y colas).
- API del BME280 de Bosch Sensortec (`components/bme280`).
- Componentes propios de los Talleres 1 y 2.
- **Claude Code (Anthropic):** comentó las trazas periódicas de `Ejercicio1.c` y `Ejercicio4.c` y redactó la base del README y los apartados de P2 y P3 a partir de los resultados medidos.
- **Google Antigravity (Gemini)** resolvió dudas y errores durante el desarrollo de P1 y P4 y redactó los apartados de P1 y P4 del README a partir de los resultados medidos.
