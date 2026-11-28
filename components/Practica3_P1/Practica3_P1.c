#include "Practica3_P1.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "esp_log.h"
#include "consola.h"

#define UMBRAL_TEMPERATURA 25.0f

static const char *TAG = "registro";

//Recurso compartido y cerrojo privados del componente
static registro_medida_t s_registro = { 0 };
static SemaphoreHandle_t s_mutex = NULL;

//Declara la variable en memoria donde se guardan las estadísticas
static registro_cuentas_t s_cuentas = { 0 };






esp_err_t registro_escribir(const bme280_datos_t *datos, int64_t instante, TickType_t plazo_ticks)
{
    if (datos == NULL) return ESP_ERR_INVALID_ARG;

    // Toma el mutex
    if (xSemaphoreTake(s_mutex, plazo_ticks) != pdTRUE) {
        s_cuentas.plazos_vencidos_escritura++;
        return ESP_ERR_TIMEOUT;
    }

    // Copia los campos
    s_registro.temp = datos->temperatura;
    s_registro.pres = datos->presion;
    s_registro.hum = datos->humedad;
    s_registro.instante = instante;

    // Devuelve el mutex
    xSemaphoreGive(s_mutex);

    return ESP_OK;
}


esp_err_t registro_leer(registro_medida_t *destino, TickType_t plazo_ticks)
{
    if (destino == NULL) return ESP_ERR_INVALID_ARG;

    // Toma el mutex
    if (xSemaphoreTake(s_mutex, plazo_ticks) != pdTRUE) {
        s_cuentas.plazos_vencidos_lectura++;
        return ESP_ERR_TIMEOUT;
    }

    // Copia el registro entero
    *destino = s_registro;

    // Devuelve el mutex
    xSemaphoreGive(s_mutex);

    return ESP_OK;
}

void registro_obtener_cuentas(registro_cuentas_t *cuentas)
{
    if (cuentas != NULL) {
        *cuentas = s_cuentas;
    }
}

void registro_poner_cuentas_a_cero(void)
{
    s_cuentas.lecturas_mezcladas = 0;
    s_cuentas.plazos_vencidos_escritura = 0;
    s_cuentas.plazos_vencidos_lectura = 0;
}

static void tarea_aviso_umbral(void *arg)
{
    registro_medida_t medida;
    bool estado_ant = false;

    while(1) {
        vTaskDelay(pdMS_TO_TICKS(97)); 
        
        if (registro_leer(&medida, pdMS_TO_TICKS(20)) == ESP_OK) {
            bool estado_act=(medida.temp > UMBRAL_TEMPERATURA);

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

static void cmd_p1_estado(char *args)
{
    registro_medida_t medida;
    if (registro_leer(&medida, pdMS_TO_TICKS(20)) == ESP_OK) {
        printf("Ultima medida: Temp=%.2f C, Pres=%.2f hPa, Hum=%.2f %%, Instante=%lld us\n",
               medida.temp, medida.pres / 100.0f, medida.hum, (long long)medida.instante);
    } else {
        printf("Error: plazo vencido al leer el registro\n");
    }
}

void run_Practica3_p1(void) {
    ESP_LOGI(TAG, "Iniciando Practica 3 - P1 (Recurso compartido)");
   
    //Creación del mutex 
    if (s_mutex == NULL) {
        s_mutex = xSemaphoreCreateMutex();
        if (s_mutex == NULL) {
            ESP_LOGE(TAG, "Error al crear el mutex");
            return;
        }
    }
    

    consola_registrar_comando("p1_estado", "Lee la ultima medida del registro", cmd_p1_estado);    
    xTaskCreatePinnedToCore(tarea_aviso_umbral, "AvisoUmbral", 3072, NULL, 3, NULL, 1);
}
