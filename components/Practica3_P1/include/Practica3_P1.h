#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "bme280_port.h"

//Estructura del registro compartido de la última medida.
typedef struct {
    float temp;
    uint32_t seq_temp;

    float pres;
    uint32_t seq_pres;

    float hum;
    uint32_t seq_hum;

    int64_t instante;
    uint32_t seq_instante;
} registro_medida_t;

//Estructura para consultar los contadores de diagnóstico.
typedef struct {
    uint32_t lecturas_mezcladas;
    uint32_t plazos_vencidos_escritura;
    uint32_t plazos_vencidos_lectura;
} registro_cuentas_t;

void run_Practica3_p1(void);

//bme280_datos_t contiene los datos y pertenece al componente bme280_port.h.
esp_err_t registro_escribir(const bme280_datos_t *datos, int64_t instante, TickType_t plazo_ticks);
esp_err_t registro_leer(registro_medida_t *destino, TickType_t plazo_ticks);

//Obtener copia de los contadores de diagnóstico
void registro_obtener_cuentas(registro_cuentas_t *cuentas);
//Poner a cero los contadores de diagnóstico
void registro_poner_cuentas_a_cero(void);