#include "Practica3_P1.h"
#include "consola.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include <stdlib.h>
#include <string.h>

#define UMBRAL_TEMPERATURA 25.0f

static const char *TAG = "registro";

// Recurso compartido y cerrojo privados del componente
static registro_medida_t s_registro = {0};
static SemaphoreHandle_t s_mutex = NULL;

// Declara la variable en memoria donde se guardan las estadísticas
static registro_cuentas_t s_cuentas = {0};

static bool s_usar_mutex = true; // Variable para controlar el uso del mutex
static uint32_t s_espera_ms = 0; // Contador de espera en milisegundos para
                                 // simular retraso en la lectura del registro
static uint32_t s_num_medida =
    0; // Contador de número de medida que incremenra en cada escrritura

esp_err_t registro_escribir(const bme280_datos_t *datos, int64_t instante,
                            TickType_t plazo_ticks) {
  // Se copian a variables locales para evitar que cambien mientras se ejecuta
  // la función
  const bool usar_mutex = s_usar_mutex;
  const uint32_t espera_ms = s_espera_ms;

  if (datos == NULL)
    return ESP_ERR_INVALID_ARG;

  // Toma el mutex
  if (usar_mutex) {
    if (xSemaphoreTake(s_mutex, plazo_ticks) != pdTRUE) {
      s_cuentas.plazos_vencidos_escritura++;
      return ESP_ERR_TIMEOUT;
    }
  }

  // Nueva medida: incrementamos el número de secuencia
  s_num_medida++;

  // Copia los campos junto al número de la medida que los escribió
  s_registro.temp = datos->temperatura;
  s_registro.seq_temp = s_num_medida;
  if (espera_ms > 0)
    vTaskDelay(pdMS_TO_TICKS(espera_ms));

  s_registro.pres = datos->presion;
  s_registro.seq_pres = s_num_medida;
  if (espera_ms > 0)
    vTaskDelay(pdMS_TO_TICKS(espera_ms));

  s_registro.hum = datos->humedad;
  s_registro.seq_hum = s_num_medida;
  if (espera_ms > 0)
    vTaskDelay(pdMS_TO_TICKS(espera_ms));

  s_registro.instante = instante;
  s_registro.seq_instante = s_num_medida;

  // Devuelve el mutex
  if (usar_mutex) {
    xSemaphoreGive(s_mutex);
  }

  return ESP_OK;
}

esp_err_t registro_leer(registro_medida_t *destino, TickType_t plazo_ticks) {
  const bool usar_mutex = s_usar_mutex;

  if (destino == NULL)
    return ESP_ERR_INVALID_ARG;

  // Toma el mutex
  if (usar_mutex) {
    if (xSemaphoreTake(s_mutex, plazo_ticks) != pdTRUE) {
      s_cuentas.plazos_vencidos_lectura++;
      return ESP_ERR_TIMEOUT;
    }
  }

  // Copia el registro entero
  *destino = s_registro;

  // Devuelve el mutex
  if (usar_mutex) {
    xSemaphoreGive(s_mutex);
  }

  // Comprueba si se han mezclado campos de medidas distintas
  if (destino->seq_temp != destino->seq_pres ||
      destino->seq_pres != destino->seq_hum ||
      destino->seq_hum != destino->seq_instante) {
    s_cuentas.lecturas_mezcladas++;
  }

  return ESP_OK;
}

void registro_obtener_cuentas(registro_cuentas_t *cuentas) {
  if (cuentas != NULL) {
    *cuentas = s_cuentas;
  }
}

void registro_poner_cuentas_a_cero(void) {
  s_cuentas.lecturas_mezcladas = 0;
  s_cuentas.plazos_vencidos_escritura = 0;
  s_cuentas.plazos_vencidos_lectura = 0;
}

static void tarea_aviso_umbral(void *arg) {
  registro_medida_t medida;
  bool estado_ant = false;

  const TickType_t xPeriodo = pdMS_TO_TICKS(97);
  TickType_t xUltimoDespertar = xTaskGetTickCount();

  while (1) {
    vTaskDelayUntil(&xUltimoDespertar, xPeriodo);

    if (registro_leer(&medida, pdMS_TO_TICKS(20)) == ESP_OK) {
      bool estado_act = (medida.temp > UMBRAL_TEMPERATURA);

      // Comprueba si la temperatura supera el umbral
      if (estado_act != estado_ant) {
        if (estado_act) {
          printf("La temperatura ha subido a %.2f C\n", medida.temp);
        } else {
          printf("La temperatura ha bajado a %.2f C\n", medida.temp);
        }
        estado_ant = estado_act;
      }

    } else {
      ESP_LOGE(TAG, "Error al leer el registro");
    }
  }
}

static void cmd_p1_estado(char *args) {
  registro_medida_t medida;
  if (registro_leer(&medida, pdMS_TO_TICKS(20)) == ESP_OK) {
    printf("Ultima medida: Temp=%.2f C, Pres=%.2f hPa, Hum=%.2f %%, "
           "Instante=%lld us\n",
           medida.temp, medida.pres / 100.0f, medida.hum,
           (long long)medida.instante);
  } else {
    printf("Error: plazo vencido al leer el registro\n");
  }
}

static void cmd_p1_mutex(char *args) {
  if (args != NULL && strlen(args) > 0) {
    s_usar_mutex = (atoi(args) != 0);
  }
  printf("Mutex P1: %s\n", s_usar_mutex ? "ACTIVADO" : "DESACTIVADO");
}

static void cmd_p1_espera(char *args) {
  if (args != NULL && strlen(args) > 0) {
    int val = atoi(args);
    if (val < 0 || val > 25) {
      printf("Error: espera debe ser 0 a 25 ms (3 esperas <= 75 ms < periodo "
             "de lectura del sensor)\n");
      return;
    }
    s_espera_ms = (uint32_t)val;
  }
  printf("Espera entre campos: %lu ms (escritura total: %lu ms)\n",
         (unsigned long)s_espera_ms, (unsigned long)(s_espera_ms * 3));
}

static void cmd_p1_cuentas(char *args) {
  printf("--- Cuentas P1 (%s, espera: %lu ms) ---\n",
         s_usar_mutex ? "CON MUTEX" : "SIN MUTEX", (unsigned long)s_espera_ms);
  printf("  Lecturas mezcladas:          %lu\n",
         (unsigned long)s_cuentas.lecturas_mezcladas);
  printf("  Plazos vencidos (escritura): %lu\n",
         (unsigned long)s_cuentas.plazos_vencidos_escritura);
  printf("  Plazos vencidos (lectura):   %lu\n",
         (unsigned long)s_cuentas.plazos_vencidos_lectura);
}

static void cmd_p1_reset(char *args) {
  registro_poner_cuentas_a_cero();
  printf("Cuentas P1 puestas a cero.\n");
}

void run_Practica3_p1(void) {
  ESP_LOGI(TAG, "Iniciando Practica 3 - P1 (Recurso compartido)");

  // Creación del mutex
  if (s_mutex == NULL) {
    s_mutex = xSemaphoreCreateMutex();
    if (s_mutex == NULL) {
      ESP_LOGE(TAG, "Error al crear el mutex");
      return;
    }
  }

  consola_registrar_comando("p1_estado",
                            "Practica 3 P1 - Lee la ultima medida del registro",
                            cmd_p1_estado);
  consola_registrar_comando(
      "p1_mutex",
      "Practica 3 P1 - Activa/desactiva el mutex (0=desactivar, 1=activar)",
      cmd_p1_mutex);
  consola_registrar_comando("p1_espera",
                            "Practica 3 P1 - Fija espera entre campos (0-25)",
                            cmd_p1_espera);
  consola_registrar_comando(
      "p1_cuentas", "Practica 3 P1 - Muestra los contadores de diagnostico",
      cmd_p1_cuentas);
  consola_registrar_comando(
      "p1_reset", "Practica 3 P1 - Pone a cero los contadores de diagnostico",
      cmd_p1_reset);

  xTaskCreatePinnedToCore(tarea_aviso_umbral, "AvisoUmbral", 3072, NULL, 5,
                          NULL, 1);
}
