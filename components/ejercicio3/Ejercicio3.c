#include "ejercicio3.h"

#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

#include "consola.h"
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_timer.h"

#include "filtro.h"
#include "pines.h"
#include "portmacro.h"
#include "pulsador.h"
#include "cola.h"

#include "freertos/semphr.h"
#include <stdio.h>

// 5000 Hz está muy por encima de los ~100 Hz a partir de los que el ojo humano
// no percibe parpadeo
#define LEDC_FRECUENCIA 5000

// 13 bits nos da un margen de 8192 niveles para jugar con el brillo (80 MHz / 5
// kHz = 16000 pasos, 14 bits no caben)
#define LEDC_RESOLUCION LEDC_TIMER_13_BIT

// ESP-IDF admite duty en [0, 2^bits]; 2^13 = 8192 deja la salida siempre
// encendida (100 %)
#define DUTY_MAX 8192
#define DUTY_MEDIO 4096
#define FADE_TIEMPO_MS 5000

typedef enum { APAGADO, MEDIO, MAXIMO, FADE } modo_led_t;
const char *nombres_modos[] = {"APAGADO", "MEDIO", "MAXIMO", "FADE"};

static modo_led_t modo_actual = APAGADO;

static pulsador_t pulsador;

// START Practica 3: Usarsemaforos
static SemaphoreHandle_t aviso = NULL;
static volatile uint32_t t_flanco = 0;

// Guardar latencias
static uint32_t lat_n = 0;
static uint32_t lat_min = UINT32_MAX;
static uint32_t lat_max = 0;
static uint64_t lat_suma = 0;
static volatile uint32_t flancos_isr = 0;
static uint32_t flancos_base = 0;
static SemaphoreHandle_t mutex_lat = NULL;
// END

// Función que cambia el modo del led
static void cambiar_modo_led(modo_led_t modo) {
  ledc_fade_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
  ESP_LOGI("P3", "Modo actual : %s", nombres_modos[modo]);

  switch (modo) {
  case APAGADO:
    ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0, 0);
    break;
  case MEDIO:
    ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, DUTY_MEDIO,
                             0);
    break;
  case MAXIMO:
    ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, DUTY_MAX, 0);
    break;
  case FADE:
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, 0);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    vTaskDelay(1);
    ledc_set_fade_time_and_start(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, DUTY_MAX,
                                 FADE_TIEMPO_MS, LEDC_FADE_NO_WAIT);
    break;
  }
}

static void IRAM_ATTR isr_pulsador(void *arg) {

  BaseType_t despertada = pdFALSE;
  int64_t ahora = esp_timer_get_time();
  flancos_isr++;

  if (uxSemaphoreGetCountFromISR(aviso) == 0) {
    t_flanco = esp_timer_get_time();
    xSemaphoreGiveFromISR(aviso, &despertada);
  }

  cola_enviar_pulsador_isr(flancos_isr, ahora, &despertada);

  portYIELD_FROM_ISR(despertada);
}

static bool sigue_pulsado(int64_t instante_us, void *contexto) {
  int64_t falta_us = instante_us - esp_timer_get_time();
  if (falta_us > 0) {
    vTaskDelay(pdMS_TO_TICKS(falta_us / 1000) + 1);
  }
  return pulsador_pulsado(&pulsador);
}

// Tarea que se encarga de procesar los eventos del LED (pulsador y consola)
static void tarea_pulsador(void *args) {
  filtro_t filtro = {
      .guarda_us = 300000,
      .confirmar = true,
      .confirmacion_us = 20000,
  };
  filtro_reiniciar(&filtro);

  while (1) {
    bool ocupada = uxSemaphoreGetCount(aviso) > 0;
    xSemaphoreTake(aviso, portMAX_DELAY);

    uint32_t flanco = t_flanco;
    int64_t ahora = esp_timer_get_time();

    uint32_t latencia = ahora - flanco;

    //
    if (!ocupada) {
      xSemaphoreTake(mutex_lat, portMAX_DELAY);
      lat_n += 1;
      lat_suma += latencia;

      if (latencia < lat_min) {
        lat_min = latencia;
      }
      if (latencia > lat_max) {
        lat_max = latencia;
      }
      xSemaphoreGive(mutex_lat);
    }

    // El antirrebote se hace siempre, con la hora del flanco en 64 bits
    char marca = filtro_flanco(&filtro, ahora - latencia, sigue_pulsado, NULL);
    if (marca == MARCA_PULSACION) {
      modo_actual++;
      // ciclo APAGADO -> MEDIO -> MAXIMO -> FADE -> APAGADO
      if (modo_actual > FADE) {
        modo_actual = APAGADO;
      }
      cambiar_modo_led(modo_actual);
    }
  }
}

// Función pública para que la consola (Ejercicio 4) envíe el ciclo de trabajo
// sin bloquear
void ejercicio3_enviar_ciclo(int porcentaje) {
  if (porcentaje < 0)
    porcentaje = 0;
  if (porcentaje > 100)
    porcentaje = 100;

  // Convertimos de porcentaje (0-100%) al rango de resolución 13 bits (0 -
  // 8192)
  int duty = (porcentaje * DUTY_MAX) / 100;

  // Ya no hay cola: se aplica el brillo directamente desde la consola
  ledc_fade_stop(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
  ledc_set_duty_and_update(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty, 0);
}

// Imprimir latencia minima, maxima y media
static void cmd_lat(char *args) {
  xSemaphoreTake(mutex_lat, portMAX_DELAY);

  uint32_t lat_n_aux = lat_n;
  uint32_t lat_min_aux = lat_min;
  uint32_t lat_max_aux = lat_max;
  uint64_t lat_suma_aux = lat_suma;

  xSemaphoreGive(mutex_lat);

  if (lat_n_aux == 0) {
    printf("Latencia: sin muestras\n");
    return;
  }

  printf("Latencia minima: %lu, maxima: %lu, media: %ld\n", lat_min_aux,
         lat_max_aux, (unsigned long)lat_suma_aux / lat_n_aux);
}

// Reiniciar latencias
static void cmd_lat_reset(char *args) {
  xSemaphoreTake(mutex_lat, portMAX_DELAY);
  lat_n = 0;
  lat_min = UINT32_MAX;
  lat_max = 0;
  lat_suma = 0;
  xSemaphoreGive(mutex_lat);
  printf("Latencias reiniciadas\n");
}

static void cmd_flancos_isr(char *args) {
  printf("Flancos ISR: %lu\n", (unsigned long)flancos_isr - flancos_base);
}

static void cmd_flancos_isr_reset(char *args) {
  flancos_base = flancos_isr;
  printf("Flancos ISR reseteados\n");
}

void run_ejercicio3(void) {

  // Configuración del temporizador
  const ledc_timer_config_t temporizador = {
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .duty_resolution = LEDC_RESOLUCION,
      .timer_num = LEDC_TIMER_0,
      .freq_hz = LEDC_FRECUENCIA,
      .clk_cfg = LEDC_AUTO_CLK,
  };

  // Aplicamos la configuración del temporizador
  ESP_ERROR_CHECK(ledc_timer_config(&temporizador));

  // Configuración del canal
  const ledc_channel_config_t canal = {
      .gpio_num = PIN_LED,
      .speed_mode = LEDC_LOW_SPEED_MODE,
      .channel = LEDC_CHANNEL_0,
      .timer_sel = LEDC_TIMER_0,
  };

  // Instalamos la función de fade
  ledc_fade_func_install(0);

  // Aplicamos la configuración del canal
  ESP_ERROR_CHECK(ledc_channel_config(&canal));

  // Iniciamos el pulsador
  ESP_ERROR_CHECK(
      pulsador_iniciar(&pulsador, PIN_PULSADOR, PULSADOR_NIVEL_PULSADO));

  // El semáforo se crea ANTES de activar la interrupción: si llegara un
  // flanco con aviso == NULL, la placa se reiniciaría
  aviso = xSemaphoreCreateBinary();

  mutex_lat = xSemaphoreCreateMutex();

  gpio_install_isr_service(0);
  gpio_isr_handler_add(PIN_PULSADOR, isr_pulsador, NULL);

  // Prioridad 7: por encima de todas las tareas propias que pueden ejecutarse
  // en el núcleo 0 (Tarea1 3, Sensor 4, consola 6 sin afinidad)
  xTaskCreatePinnedToCore(tarea_pulsador, "Pulsador", 3072, NULL, 7, NULL, 0);

  // Estado inicial
  modo_actual = APAGADO;
  cambiar_modo_led(modo_actual);

  // Registrar comandos para Practica3_P3
  consola_registrar_comando("lat", "Practica 3 P3 => Latencia: min/media/max",
                            cmd_lat);
  consola_registrar_comando(
      "lat_reset", "Practica 3 P3 => Pone a cero las latencias", cmd_lat_reset);
  consola_registrar_comando("flancos", "Practica 3 P3 => Flancos ISR",
                            cmd_flancos_isr);
  consola_registrar_comando("flancos0",
                            "Practica 3 P3 => Reiniciar contadores ISR",
                            cmd_flancos_isr_reset);
}