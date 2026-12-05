#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"

typedef enum {
    SUCESO_SENSOR_MEDIDA = 0,
    SUCESO_SENSOR_ERROR,
    SUCESO_PULSADOR_FLANCO
} tipo_suceso_t;

/* Estructura para la cola*/
typedef struct {
    tipo_suceso_t  tipo;         /* tipo de suceso*/
    uint32_t  dato;         /* Número de la medida*/
    int64_t  instante;    /* Marca de tiempo */
} estructura_cola_t;

//Crea la cola y arranca la tarea guardiana.
//Debe llamarse antes de arrancar el sensor (ejercicio2) y el pulsador (ejercicio3).
void run_practica3_p4(void);

// Envía un suceso del sensor (medida o lectura fallida) a la cola.
esp_err_t cola_enviar_sensor(tipo_suceso_t tipo, uint32_t dato, int64_t instante);

/* Envía un suceso de flanco del pulsador desde su rutina de interrupción (ISR). */
esp_err_t cola_enviar_pulsador_isr(uint32_t num_flanco, int64_t instante, BaseType_t *despertada);