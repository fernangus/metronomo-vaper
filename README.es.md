[English](README.md) | [Español](README.es.md)

# Metrónomo de bolsillo con la placa de un vaper

Metrónomo hecho con la placa **MRG009-Y54-V1.3** de un cigarrillo electrónico. Aprovecha su pantalla, su batería y su carga por USB-C, con un programa nuevo grabado en el chip.

<p align="center"><img src="fotos/metronomo.jpg" width="420" alt="Metrónomo funcionando"></p>

**Vídeo:** [verlo funcionando en YouTube](https://youtu.be/IzV3OrHwKGQ)

## La placa

Nombre impreso en la placa: **MRG009-Y54-V1.3**

| Lado de los cables | Lado del chip |
|---|---|
| ![Lado de los cables](fotos/placa-cables.jpg) | ![Lado del chip](fotos/placa-chip.jpg) |

![Pantalla](fotos/pantalla.jpg)

## Cómo trabajan el chip y la placa

El chip (U1) es un **PUYA C616EE15**: un ARM Cortex-M0+ a 24 MHz con 24 KB de memoria para el programa y 2 KB de RAM. No estaba protegido, así que se puede grabar.

| Parte | Cómo funciona |
|---|---|
| Pantalla | 66 grupos de luces con solo 10 líneas (charlieplexing). El chip las enciende por turnos, tan rápido que parecen fijas |
| H1 y H2 | Salidas de potencia. El chip las activa con dos MOSFET (Q1 y Q2), desde PA1 y PA3. H1 mueve el zumbador |
| M1 y M2 | Entradas de los sensores de soplado, en PA6 y PA7. Ahora leen el giro del encoder |
| H2+ | El chip también puede leer esta salida, y por ahí entra el pulsador del encoder |
| U2 (BC1502) | Carga la batería desde el USB-C. El chip detecta el cable en PB1 |
| Batería | El chip calcula la carga con su referencia interna de 1,2 V |

Las 10 líneas de la pantalla:

| Línea | Pines | Línea | Pines |
|---|---|---|---|
| 0 | PB2 + PA8 | 5 | PB4 |
| 1 | PA9 + PA10 | 6 | PB5 |
| 2 | PA11 + PA12 | 7 | PB6 + PB7 |
| 3 | PA15 | 8 | PB8 + PF4 |
| 4 | PB3 | 9 | PA0 + PF3 |

| Detalle: cargador y Q2 | Detalle: chip y Q1 |
|---|---|
| ![Detalle del cargador](fotos/placa-detalle-1.jpg) | ![Detalle del chip](fotos/placa-detalle-2.jpg) |

## Componentes

- Placa MRG009-Y54-V1.3 con su pantalla
- Batería del propio vaper
- Encoder HW-040
- Zumbador magnético de ordenador (17-20 Ω) con un diodo de silicio. También se puede utilizar un piezo
- Para grabar: una Raspberry Pi Pico y un interruptor

## Conexiones

![Esquema de montaje](esquemas/montaje.png)

| Placa | Va a | Cable |
|---|---|---|
| M1− | **+** del encoder | amarillo |
| M1G | **CLK** del encoder | blanco |
| M1+ | **GND** del encoder | marrón |
| H2+ | **SW** del encoder | azul |
| M2G | **DT** del encoder | naranja |
| H1+ | **+** del zumbador y raya del diodo | rojo |
| H1− | **−** del zumbador y el otro lado del diodo | negro |
| B+ | **+** de la batería | rojo |
| B− | **−** de la batería | negro |

El **+** y el **GND** del encoder van cruzados a propósito: esta placa lee las entradas cuando reciben positivo.

![Cables soldados](fotos/cables.jpg)

En la foto, los cuatro hilos amarillos finos son los de grabar.

## Grabar el programa

![Esquema de grabación](esquemas/grabacion.png)

Los cuatro puntos están debajo del texto MRG009-Y54-V1.3. Se cuentan de izquierda a derecha, con la pantalla hacia arriba.

| Punto | Señal | Pico |
|---|---|---|
| 1 | 3,3 V | pin 36 (3V3), **pasando por el interruptor** |
| 2 | SWCLK | pin 4 (GP2) |
| 3 | SWDIO | pin 5 (GP3) |
| 4 | GND | pin 3 (GND) |

1. Graba en la Pico `debugprobe_on_pico.uf2`, de [raspberrypi/debugprobe](https://github.com/raspberrypi/debugprobe/releases).
2. Instala pyOCD:
   ```
   pip install pyocd
   ```
3. Desde la carpeta `programa`, ejecuta:
   ```
   python grabar.py metronomo.bin
   ```
4. Mientras pone "Conectando...", **apaga y enciende el interruptor de los 3,3 V**.
5. Cuando salga "LISTO", ya está grabado.

**El interruptor hace falta en la primera grabación.** El programa original duerme el chip a los pocos segundos y desactiva los pines de grabar, así que hay que conectar justo después de darle corriente. El programa del metrónomo no toca esos pines, y las siguientes veces ya no hace falta.

## Uso

| Acción | Qué hace |
|---|---|
| Girar | Cambia los BPM, de 30 a 199. Girando rápido va de 4 en 4 |
| Pulsar | Cambia el compás: 2, 3, 4, 5 o 6 tiempos |
| Mantener pulsado y girar | Cambia el volumen, de 0 a 6 |
| Mantener pulsado 6 segundos | Apaga, con cuenta atrás en la pantalla |
| Pulsar o girar, apagado | Enciende y enseña el % de batería |

En la pantalla, el hexágono izquierdo marca el tiempo del compás y el derecho avanza dentro de cada tiempo. Los bordes se mueven como un péndulo, y en el primer tiempo se encienden también los remolinos rojos y el logo.

## Archivos

| Archivo | Qué es |
|---|---|
| `programa/metronomo.bin` | Programa listo para grabar |
| `programa/metronomo.c` | Código del programa |
| `programa/flash.ld` | Mapa de memoria para compilarlo |
| `programa/grabar.py` | Graba el programa con la Pico |

Para compilarlo (con `pip install ziglang`), desde la carpeta `programa`:

```
python -m ziglang cc -target thumb-freestanding-eabi -mcpu=cortex_m0plus -Os -ffreestanding -fno-builtin -nostdlib -fno-sanitize=all -T flash.ld metronomo.c -o metronomo.elf
python -m ziglang objcopy -O binary metronomo.elf metronomo.bin
```
