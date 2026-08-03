# Conexiones

## ILI9341 SPI

| ILI9341 | ESP32-WROOM-32 |
|---|---:|
| SCK / CLK | GPIO18 |
| MOSI / SDI | GPIO23 |
| CS | GPIO5 |
| DC / RS | GPIO2 |
| RST | GPIO4 |
| LED / BL | GPIO21 |
| GND | GND |

MISO no es necesario para escritura únicamente.

## Joystick

Los pulsadores son activos en nivel bajo y se conectan entre GPIO y GND.

| Función | GPIO |
|---|---:|
| UP | 25 |
| DOWN | 26 |
| LEFT | 27 |
| RIGHT | 32 |
| ENTER | 33 |

## Sensor de presión

Sensor: 0-174 PSI, salida de 0,5-4,5 V.

```text
Sensor OUT --- 10 kOhm ---+--- GPIO34
                           |
                          20 kOhm
                           |
                          GND
```

El sensor, el divisor y el ESP32 deben compartir GND.

## Salida lógica

- GPIO17: salida de mando.
- En esta etapa debe probarse con LED, multímetro o entrada aislada.
- No conectar directamente a un motor ni a la red eléctrica.
