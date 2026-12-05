#include "Practica3_P1.h"
#include "ejercicio1.h"
#include "ejercicio2.h"
#include "ejercicio3.h"
#include "ejercicio4.h"
#include "practica3_p2.h"
#include "cola.h"

void app_main(void) {
  run_Practica3_p1(); //Se crea el mutex antes de arrancar el sensor (ejercicio2), para evitar que tarea_sensor pueda acceder al registro antes de que app_main haya creado el mutex.
  run_practica3_p4(); //Se crea la cola antes que el sensor (ej2) y el pulsador (ej3)
  run_ejercicio1();
  run_ejercicio2();
  run_ejercicio3();
  run_ejercicio4();
  run_practica3_p2();
}