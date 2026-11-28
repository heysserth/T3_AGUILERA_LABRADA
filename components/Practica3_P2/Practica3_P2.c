

#include "freertos/FreeRTOS.h"
#include "freertos/idf_additions.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "consola.h"
#include "driver/gpio.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "freertos/semphr.h"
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

static void tarea_baja(void *arg) {

  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}

static void tarea_media(void *arg) {

  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}

static void tarea_alta(void *arg) {

  while (1) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
  }
}

static void dar_vueltas(uint32_t n) {
  volatile uint32_t x = 0; // volatile: que el compilador no borre el bucle
  for (uint32_t i = 0; i < n; i++) {
    x = x + i;
  }
}
static void trabajo_cpu(uint32_t ms) { dar_vueltas(ms * VUELTAS_POR_MS); }

void run_practica3_p2(void) {

  // Calibrar vueltas por segundo
  //   int64_t inicio = esp_timer_get_time();
  //   // dar_vueltas(100000);
  //   trabajo_cpu(100);
  //   int64_t tardado_us = esp_timer_get_time() - inicio;
  //   ESP_LOGI(TAG, "trabajo_cpu(100) tarda %lld us", tardado_us);

  ESP_LOGI(TAG, "P2");

  cerrojo_mutex = xSemaphoreCreateMutex();
  cerrojo_semaforo = xSemaphoreCreateBinary();

  xSemaphoreGive(cerrojo_semaforo);

  fin_prueba = xSemaphoreCreateCounting(3, 0);

  xTaskCreatePinnedToCore(tarea_baja, "Tarea: baja", 3072, NULL,
                          PRIORIDAD_tarea_baja, &task_baja_handle, nucleo);
  xTaskCreatePinnedToCore(tarea_media, "Tarea: media", 3072, NULL,
                          PRIORIDAD_tarea_media, &task_media_handle, nucleo);
  xTaskCreatePinnedToCore(tarea_alta, "Tarea: alta", 3072, NULL,
                          PRIORIDAD_tarea_alta, &task_alta_handle, nucleo);

  // // Registramos cada modo directamente como comando
  // consola_registrar_comando("p",    "Modo parada",    cmd_parada);
  // consola_registrar_comando("t",    "Modo turnos",    cmd_turnos);
  // consola_registrar_comando("i", "Modo inanicion", cmd_inanicion);
  // consola_registrar_comando("c", "Modo corregida", cmd_corregida);

  // consola_iniciar(6); /* Prioridad 6 de FreeRTOS */
}