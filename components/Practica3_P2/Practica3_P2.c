

#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/projdefs.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "consola.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/semphr.h"
#include "portmacro.h"
#include "pulsador.h"
#include <stdint.h>

#define PRIORIDAD_tarea_baja 1
#define PRIORIDAD_tarea_media 2
#define PRIORIDAD_tarea_alta 3

#define nucleo 1
#define VUELTAS_POR_MS 15456 // medido: 100000 vueltas = 6470 us

static const char *TAG = "p2";

static TaskHandle_t task_baja_handle = NULL;
static TaskHandle_t task_media_handle = NULL;
static TaskHandle_t task_alta_handle = NULL;

static SemaphoreHandle_t cerrojo_semaforo = NULL;
static SemaphoreHandle_t cerrojo_mutex = NULL;

static SemaphoreHandle_t cerrojo_actual = NULL;

static uint32_t ms_baja = 100;
static uint32_t ms_media = 200;
#define PLAZO_ALTA_MS 1000 // mayor que baja + media (max 300 + 300) con margen

// Recurso compartido de prueba
static uint32_t recurso = 0;

// Resultados (cada tarea apunta los suyos)
static int64_t t_baja_toma, t_baja_suelta;
static UBaseType_t prio_baja_con_cerrojo, prio_baja_despues;
static int64_t t_alta_pide, t_alta_obtiene;
static bool alta_plazo_vencido;
static int64_t t_media_empieza, t_media_termina;

// Aviso de "he terminado" hacia la consola
static SemaphoreHandle_t fin_prueba = NULL;

static void dar_vueltas(uint32_t n) {
  volatile uint32_t x = 0; // volatile: que el compilador no borre el bucle
  for (uint32_t i = 0; i < n; i++) {
    x += i;
  }
}
static void trabajo_cpu(uint32_t ms) { dar_vueltas(ms * VUELTAS_POR_MS); }

static void tarea_baja(void *arg) {

  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    // Tomo el cerrojo
    xSemaphoreTake(cerrojo_actual, portMAX_DELAY);

    // Registro el momento en que tomo el cerrojo
    t_baja_toma = esp_timer_get_time();

    // Avisa a la tarea alta
    xTaskNotifyGive(task_alta_handle);

    // Obtener la prioridad con cerrojo
    prio_baja_con_cerrojo = uxTaskPriorityGet(NULL);

    // Avisar a la tarea media
    xTaskNotifyGive(task_media_handle);

    // Trabajar
    trabajo_cpu(ms_baja);

    // Usar el recurso
    recurso++;

    // Registro cuando suelto el cerrojo
    t_baja_suelta = esp_timer_get_time();

    // Doy el cerrojo
    xSemaphoreGive(cerrojo_actual);

    // Obtener la prioridad después de soltar el cerrojo
    prio_baja_despues = uxTaskPriorityGet(NULL);

    // Avisar de que he terminado
    xSemaphoreGive(fin_prueba);
  }
}

static void tarea_media(void *arg) {

  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    t_media_empieza = esp_timer_get_time();

    trabajo_cpu(ms_media);

    t_media_termina = esp_timer_get_time();

    xSemaphoreGive(fin_prueba);
  }
}

static void tarea_alta(void *arg) {

  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);

    t_alta_pide = esp_timer_get_time();

    BaseType_t ok =
        xSemaphoreTake(cerrojo_actual, pdMS_TO_TICKS(PLAZO_ALTA_MS));

    t_alta_obtiene = esp_timer_get_time();

    // Comprobar si no se ha vencido el plazo
    if (ok == pdTRUE) {
      recurso++;
      // Dar de alta
      xSemaphoreGive(cerrojo_actual);
    } else {
      alta_plazo_vencido = true;
    }

    // Avisar de que he terminado
    xSemaphoreGive(fin_prueba);
  }
}

static void cmd_inv(char *args) {

  if (args == NULL) {
    printf("Formato incorrecto: Ejmplo: inv s 100 50");
    return;
  }

  char tipo = 0;
  int b = 100, m = 200;
  sscanf(args, " %c %d %d", &tipo, &b, &m);

  // Comprobar que el tipo de tarea es correcto
  if (tipo != 's' && tipo != 'm') {
    printf("Tipo incorrecto, permitidos: s || m\n");
    return;
  }
  // Validar rango del tiempo
  if (b < 1 || b > 300 || m < 1 || m > 300) {
    printf("El tiempo debe estar entre 1 y 300");
    return;
  }

  // Asignar cerrojo según el tipo
  cerrojo_actual = tipo == 's' ? cerrojo_semaforo : cerrojo_mutex;

  // Actualizar tiempos
  ms_baja = b;
  ms_media = m;
  alta_plazo_vencido = false;

  // Notificar a baja para iniciar el ciclo
  xTaskNotifyGive(task_baja_handle);

  // Esperar que las pruebas terminen
  for (int i = 0; i < 3; i++) {
    if (xSemaphoreTake(fin_prueba, pdMS_TO_TICKS(2000)) != pdTRUE) {
      printf("Error: la prueba no ha terminado\n");
      return;
    }
  }

  // Mostrar resultados
  printf("-----------------BAJA-------------------\n");
  printf("Cerrojo: %s \n", tipo == 's' ? "Semaforo" : "Mutex");
  printf("Tiempo que toma el cerrojo (baja): %lld\n",
         t_baja_suelta - t_baja_toma);
  printf("Prioridad baja con cerrojo: %d\n", prio_baja_con_cerrojo);
  printf("Prioridad baja despues del cerrojo: %d\n", prio_baja_despues);
  printf("-----------------ALTA-------------------\n");

  printf("Espera de la alta: %lld \n", t_alta_obtiene - t_alta_pide);
  printf("-----------------MEDIA-------------------\n");

  printf("Tiempo que empieza la tarea media desde que se la alta pide el "
         "cerrojo: %lld\n",
         t_media_empieza - t_alta_pide);
  printf("Tiempo que termina la tarea media desde que se la alta pide el "
         "cerrojo: %lld\n",
         t_media_termina - t_alta_pide);
  printf("-----------------FIN--------------------\n");
  printf("Plazo vencido: %d\n", alta_plazo_vencido);
}

void run_practica3_p2(void) {

  // Calibrar vueltas por segundo
  //   int64_t inicio = esp_timer_get_time();
  //   // dar_vueltas(100000);
  //   trabajo_cpu(100);
  //   int64_t tardado_us = esp_timer_get_time() - inicio;
  //   ESP_LOGI(TAG, "trabajo_cpu(100) tarda %lld us", tardado_us);

  ESP_LOGI(TAG, "P2");

  // Definición de los cerrojos
  cerrojo_mutex = xSemaphoreCreateMutex();
  cerrojo_semaforo = xSemaphoreCreateBinary();

  // Doy el semáforo para que la tarea baja pueda iniciar
  xSemaphoreGive(cerrojo_semaforo);

  // Definición de las semaforos para fin de pruebas
  fin_prueba = xSemaphoreCreateCounting(3, 0);

  // Creación de las tareas
  xTaskCreatePinnedToCore(tarea_baja, "Tarea: baja", 3072, NULL,
                          PRIORIDAD_tarea_baja, &task_baja_handle, nucleo);
  xTaskCreatePinnedToCore(tarea_media, "Tarea: media", 3072, NULL,
                          PRIORIDAD_tarea_media, &task_media_handle, nucleo);
  xTaskCreatePinnedToCore(tarea_alta, "Tarea: alta", 3072, NULL,
                          PRIORIDAD_tarea_alta, &task_alta_handle, nucleo);

  consola_registrar_comando(
      "inv", "Practica 3 P2 => Inversion: inv <s|m> [baja_ms] [media_ms]",
      cmd_inv);
}