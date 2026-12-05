/* cola.c - Implementación del componente cola. */
#include "cola.h"

#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "consola.h"

static const char *TAG = "cola";

#define COLA_LONGITUD 16

static QueueHandle_t s_cola = NULL;
static uint32_t s_sensor_envios = 0;
static uint32_t s_sensor_fallidos = 0;

static uint32_t s_pulsador_envios = 0;
static uint32_t s_pulsador_fallidos = 0;

static uint32_t s_recibidos = 0;
static uint32_t s_ocupacion_max = 0;

static void tarea_guardiana(void *arg)
{
    estructura_cola_t mensaje; //Copia del mensaje recibido de la cola

    while (1) {
        //portMAX_DELAY: espera indefinida hasta que haya un mensaje en la cola
        //Si recibe un mensaje, lo copia de s_cola a mensaje
        if (xQueueReceive(s_cola, &mensaje, portMAX_DELAY) == pdTRUE) {
            s_recibidos++;

            // Ocupación justo antes de sacar: los que quedan + el recién sacado
            uint32_t ocupacion = (uint32_t)uxQueueMessagesWaiting(s_cola) + 1;

            if (ocupacion > COLA_LONGITUD) {
                ocupacion = COLA_LONGITUD;
            }
            if (ocupacion > s_ocupacion_max) {
                s_ocupacion_max = ocupacion;
            }

            switch (mensaje.tipo) {
            case SUCESO_SENSOR_MEDIDA:
                printf("[SENSOR] Medida #%lu (%lld us)\n",
                       (unsigned long)mensaje.dato, (long long)mensaje.instante);
                break;
            case SUCESO_SENSOR_ERROR:
                printf("[SENSOR] Error=%ld (%lld us)\n",
                       (long)mensaje.dato, (long long)mensaje.instante);
                break;
            case SUCESO_PULSADOR_FLANCO:
                printf("[PULSADOR] Flanco #%lu (%lld us)\n",
                       (unsigned long)mensaje.dato, (long long)mensaje.instante);
                break;
            }
        }
    }
}

esp_err_t cola_enviar_sensor(tipo_suceso_t tipo, uint32_t dato, int64_t instante)
{
    //Se construye el mensaje a enviar a la cola
    estructura_cola_t mensaje = {
        .tipo = tipo,
        .dato = dato,
        .instante = instante,
    };

    // Cuenta el envío 
    s_sensor_envios++;

    // Enviar el mensaje a la cola
    if (xQueueSend(s_cola, &mensaje, 0) != pdTRUE) {
        s_sensor_fallidos++;
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

esp_err_t cola_enviar_pulsador_isr(uint32_t num_flanco, int64_t instante, BaseType_t *despertada)
{
    //Se construye el mensaje a enviar a la cola
    estructura_cola_t msg = {
        .tipo = SUCESO_PULSADOR_FLANCO,
        .dato = num_flanco,
        .instante = instante,
    };

    // Cuenta el envío 
    s_pulsador_envios++;

    // Enviar el mensaje a la cola
    if (xQueueSendFromISR(s_cola, &msg, despertada) != pdTRUE) {
        s_pulsador_fallidos++;
        return ESP_ERR_TIMEOUT;
    }

    return ESP_OK;
}

static void cmd_cola(char *args)
{
    //Se copian las cuentas a variables locales para evitar que cambien mientras se imprimen
    uint32_t sens_env = s_sensor_envios;
    uint32_t sens_fal = s_sensor_fallidos;
    uint32_t puls_env = s_pulsador_envios;
    uint32_t puls_fal = s_pulsador_fallidos;
    uint32_t rec      = s_recibidos;
    uint32_t en_cola  = (uint32_t)uxQueueMessagesWaiting(s_cola);

    printf("\n--- [CUENTAS DE LA COLA (P4)] ---\n");
    printf("  Sensor   -> envios: %lu, fallidos: %lu\n",
           (unsigned long)sens_env, (unsigned long)sens_fal);
    printf("  Pulsador -> envios: %lu, fallidos: %lu\n",
           (unsigned long)puls_env, (unsigned long)puls_fal);
    printf("  Total (envios - fallidos): %lu\n",
           (unsigned long)((sens_env - sens_fal) + (puls_env - puls_fal)));
    printf("  Guardiana recibidos:       %lu (en cola ahora: %lu)\n",
           (unsigned long)rec, (unsigned long)en_cola);
    printf("  Longitud cola: %d | Ocupacion maxima: %lu\n\n",
           COLA_LONGITUD, (unsigned long)s_ocupacion_max);
}

void run_practica3_p4(void)
{
    ESP_LOGI(TAG, "Creando la cola y arrancando la tarea guardiana...");
        if (s_cola == NULL) {
            s_cola = xQueueCreate(COLA_LONGITUD, sizeof(estructura_cola_t));
            if (s_cola == NULL) {
                ESP_LOGE(TAG, "Error al crear la cola");
                return;
            }
        }

    consola_registrar_comando("cola", "Practica 3 P4 => Cuentas y ocupacion de la cola", cmd_cola);
    xTaskCreatePinnedToCore(tarea_guardiana, "Guardiana", 3072, NULL, 4, NULL, 1);
    
}

