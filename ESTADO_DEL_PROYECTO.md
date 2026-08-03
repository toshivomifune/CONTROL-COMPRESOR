# Estado del proyecto

## Hardware definido

- ESP32-WROOM-32.
- Pantalla ILI9341 240 x 320 por SPI.
- Sensor de presión 0-174 PSI, 0,5-4,5 V.
- Joystick de cinco pulsadores.
- Salida lógica en GPIO17.

## Firmware implementado

1. Conversión del sensor a PSI.
2. Promedio de 16 muestras.
3. Filtro exponencial.
4. Presión de arranque configurable.
5. Presión de parada configurable.
6. Alarma configurable.
7. Tiempo mínimo de reposo.
8. Calibración por offset.
9. EEPROM.
10. Pantalla principal sin redibujado completo.
11. Menú de configuración.
12. Arranque inmediato al encender cuando corresponde.

## Problema pendiente

El pulsador LEFT no ha respondido en el montaje actual. Antes de modificar el firmware principal debe ejecutarse el diagnóstico de joystick y confirmar qué GPIO cambia realmente de HIGH a LOW.

## Próximas etapas

- Confirmar cableado LEFT/RIGHT.
- Calibrar el sensor contra un manómetro.
- Verificar GPIO17 con LED.
- Añadir entrada de presostato mecánico de respaldo.
- Diseñar interfaz aislada para contactor.
- Añadir registro de horas y ciclos de funcionamiento.
