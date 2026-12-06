# RPM3345

No soy un audiófilo exquisito ni exigente en cuanto a perfección. ¡No pretendo eso! Pero SÍ me gusta escuchar bien la música, con toda su banda audible y con la mejor calidad posible. ODIO los ruidos ajenos como el hum, y aprendí a aceptar la fritura y el rumble típicos de la mecánica (no me jode, solo se nota en las pausas, y también aprendí a filtrarlo en mis oídos). Con esta solución eliminé en un 99,9 % el hum, que era lo que más me molestaba, y además perfeccioné el funcionamiento en cuanto a velocidad y wow. Les aclaro que ni me preocupé por el flutter: eso se lo dejo a ustedes. Espero que les guste y lo adopten. Obvio que esto puede crecer y perfeccionarse.

Regulador de velocidad para giradiscos a correa con motor de continua, 33⅓ y 45 RPM. Lazo cerrado sobre el plato con un ATmega328P: mide imán por imán con un sensor hall y corrige el motor con un PWM de 62,5 kHz, fuera del rango audible.

Videos:
- [WOW.mp4](Eagle/RPM3345/V1.0/PICS/WOW.mp4): el tono del disco patrón en el osciloscopio, filmado in situ con el disco girando y el osciloscopio a la vista.
- [working.mp4](Eagle/RPM3345/V1.0/PICS/working.mp4): andando con un disco (KISS, *Music from "The Elder"*).

## Contenido

- [Objetivo](#objetivo)
- [Qué hace](#qué-hace)
- [Resultados medidos](#resultados-medidos)
- [Cómo funciona](#cómo-funciona)
- [Hardware](#hardware)
- [Fotos](#fotos)
- [Protecciones y fallas](#protecciones-y-fallas)
- [Comunicación](#comunicación)
- [Herramientas de PC](#herramientas-de-pc)
- [Compilar y grabar](#compilar-y-grabar)
- [Estructura del repositorio](#estructura-del-repositorio)
- [Estado](#estado)
- [Licencia](#licencia)

## Objetivo

Mejorar lo barato.
De una bandeja sacada un centro musical Pioneer (ni idea cual es el modelo, esta en las fotos) Armé una giradiscos (tornamesa) a mano y monté el motor original sobra la madera, originalmente colgaba del chasis. Con el motor original, 220V AC, en 33⅓ el plato giraba a más de 34,4 RPM.
Otra bandeja a correa con un motor de continua sin regulador propio, sacado de un Pioneer NXM-001, corre a la velocidad que le da la tensión: varía con la carga, la temperatura y la correa. 

- **Velocidad exacta y estable** en 33⅓ y 45, medida sobre el plato y no sobre el motor.
- **Corregir dentro de la vuelta, no solo el promedio**: con 8 imanes, el lazo ve y corrige el wow en lugar de dejarlo pasar.
- **Que el control no agregue nada propio**: ni wow por sobrecorregir, ni hum. Por eso el PWM va a 62,5 kHz, fuera del rango audible.
- **Proteger el motor y el equipo** sin depender del micro.
- **Componentes de cierta calidad pero accesibles**: todo se consigue en el mercado argentino, nada híbrido ni exótico.

## Qué hace

- Regula 33⅓ y 45 RPM mediante la generacion de PWM y con un interruptor como selector de velocidad (cerrado = 33). Arranca solo al encender.
- **Corrige imán por imán**: 8 imanes en el plato, una corrección cada ~225 ms en 33⅓.
- **Huella de los imanes**: aprende la separación real entre imanes, la guarda en EEPROM y la descuenta. Así el lazo no confunde imanes mal espaciados con wow.
- Duty fraccionario (8.8) con dithering: pasos de 1/256 de cuenta sobre un PWM de 8 bits.
- Protecciones por hardware que no dependen del micro: relé en serie con el motor, sobrecorriente con enclavamiento y watchdog analógico.
- Telemetría y parámetros por RS232 con un monitor en Python.

## Resultados medidos

Sobre la bandeja definitiva (plato de aluminio macizo de ~30 cm), con los imanes identificados:

| | 33⅓ | 45 |
|---|---|---|
| Velocidad media | 33,335 RPM | 44,987 RPM |
| Dispersión por vuelta (sd) | 0,034 % | 0,035 % |
| Dispersión imán a imán (sd) | 0,079 % | 0,073 % |

- Un lado entero de LP con la púa apoyada: ninguna caída mayor a 1 %.
- El PI no agrega wow propio: la variación rápida dentro de la vuelta queda igual que a lazo abierto (0,132 % contra 0,131 %).
- El cepillado del disco (hasta −55 % durante 16 s) no dispara fallas.
- Prácticamente sin hum del motor ni del control.


Arranque desde STOP a 33⅓, paso de la llave a 45 y arranque desde STOP a 45:

![Arranque](Eagle/RPM3345/V1.0/PICS/arranque.png)

## Cómo funciona

**Medición.** Cada pulso del hall entra por INT1 y se marca con el Timer2 a 4 µs de resolución, unas 18 ppm sobre ~225 ms. De cada imán se toman la vuelta (contra sí mismo una vuelta antes) y el tramo desde el imán anterior.

**Huella.** Mide la desviación de cada tramo respecto de 1/8 de vuelta (Q15), con el duty fijo, durante 5 + 32 vueltas, en dos mitades que tienen que coincidir. Se guarda en EEPROM con CRC. En cada arranque identifica qué imán es cuál en pocas vueltas. Si la vuelta deja de coincidir con la huella (hall errático), vuelve a identificar.

**Lazo.** Es un PI imán a imán: error en µs, integral y salida en 16.16, con anti-windup y un duty de partida aprendido por velocidad. Arranca en STARTUP y pasa a RUN al entrar en una ventana de 3,1 % o a las 2 vueltas.

**PWM.** Timer0 en fast PWM de 8 bits a 62,5 kHz por OC0A. `ISR_pwm`, en el desborde, reparte la fracción del duty.

## Hardware

Placa V1.0, la que está funcionando, en Eagle 5.11 ([Eagle/RPM3345/V1.0/](Eagle/RPM3345/V1.0/)):
- Esquema: [RPM3345.pdf](Eagle/RPM3345/V1.0/RPM3345.pdf)
- PCB: [cara TOP](Eagle/RPM3345/V1.0/RPM3345_TOP.pdf) y [cara BOT](Eagle/RPM3345/V1.0/RPM3345_BOT.pdf)
- Lista de partes: [materiales.txt](Eagle/RPM3345/V1.0/materiales.txt)

| Bloque | Implementación |
|---|---|
| Micro | ATmega328P DIP-28, cristal de 16 MHz |
| Motor | DC de 12 V de un Pioneer NXM-001 (MMC6P2RNC), sin regulador interno |
| Sensor | Hall DN6851 (Panasonic), unipolar; 8 imanes de neodimio de Ø5 × 1 mm. Entra a INT1 con 2k2 en serie y diodo a +5 V; el jumper VHS lo alimenta a 12 V o a 5 V |
| Driver | IRFZ44N (o IRLZ44N) con traslado de nivel y totem-pole desde el riel de 13,4 V; inductor de 2,5 mH en serie con el motor y 1N5819 de rueda libre |
| Alimentación | Trafo de 12 VAC, puente, 2 × 3300 µF, 7812 elevado con dos diodos en el pin de masa (riel del motor de ~13,4 V) y 3300 µF a la salida; 7805 para la lógica |
| Comunicación | RS232 con MAX232, habilitado con el jumper DEBUG |

> **Al armarla:** los BC327 que se consiguieron acá (T3 y T4, totem-pole del gate) venían con el pinout invertido respecto del footprint, probablemente truchos. Se montaron girados 180° respecto del serigrafiado. Verificar el pinout de los que se usen antes de soldar.

### Pines

| Puerto | Net | Función |
|---|---|---|
| PB2 | FUSE | Fusible, leído entre el fusible y el relé |
| PB3–PB5 | MOSI / MISO / SCK | ISP |
| PC0 | PULSE | Latido al watchdog analógico |
| PC3 | SW_RPM | Interruptor 33/45 (cerrado = 33) |
| PC4 (ADC4) | AUDIO | Tono del disco patrón (reservado) |
| PC5 | LERR | LED de error |
| PD0 / PD1 | CIN / COUT | USART |
| PD2 (INT0) | OVRC | Sobrecorriente |
| PD3 (INT1) | HALL | Sensor hall |
| PD4 | RELAY | Autorización del relé |
| PD5 | DEBUG | Jumper de DEBUG |
| PD6 (OC0A) | PWMO | PWM del motor |
| PD7 | LED_RPM | LED de velocidad |

## Fotos

En [Eagle/RPM3345/V1.0/PICS/](Eagle/RPM3345/V1.0/PICS/), en orden cronológico. Clic en una foto para verla completa.

| | |
|---|---|
| <a href="Eagle/RPM3345/V1.0/PICS/1.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/1.jpeg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/2.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/2.jpeg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/3.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/3.jpeg" width="160"></a> | El equipo Pioneer original, con la bandeja sobre el receiver. |
| <a href="Eagle/RPM3345/V1.0/PICS/4.jpg"><img src="Eagle/RPM3345/V1.0/PICS/4.jpg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/5.jpg"><img src="Eagle/RPM3345/V1.0/PICS/5.jpg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/6.jpg"><img src="Eagle/RPM3345/V1.0/PICS/6.jpg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/7.jpg"><img src="Eagle/RPM3345/V1.0/PICS/7.jpg" width="160"></a> | La caja nueva de MDF y la presentación del soporte del motor. |
| <a href="Eagle/RPM3345/V1.0/PICS/8.jpg"><img src="Eagle/RPM3345/V1.0/PICS/8.jpg" width="160"></a> | El motor montado sobre aisladores, separado del chasis. |
| <a href="Eagle/RPM3345/V1.0/PICS/9.jpg"><img src="Eagle/RPM3345/V1.0/PICS/9.jpg" width="160"></a> | El chasis de la bandeja montado en la caja, sin el plato. |
| <a href="Eagle/RPM3345/V1.0/PICS/10.jpg"><img src="Eagle/RPM3345/V1.0/PICS/10.jpg" width="160"></a> | La bandeja terminada en 2022, con la tapa. |
| <a href="Eagle/RPM3345/V1.0/PICS/11.jpg"><img src="Eagle/RPM3345/V1.0/PICS/11.jpg" width="160"></a> | La bandeja hoy, con un disco y el estabilizador. |
| <a href="Eagle/RPM3345/V1.0/PICS/12.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/12.jpeg" width="160"></a> | Montando el sensor hall. |
| <a href="Eagle/RPM3345/V1.0/PICS/13.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/13.jpeg" width="160"></a> | La plaqueta del sensor hall y el motor. |
| <a href="Eagle/RPM3345/V1.0/PICS/14.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/14.jpeg" width="160"></a> | El plato visto de abajo, con los imanes. |
| <a href="Eagle/RPM3345/V1.0/PICS/19.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/19.jpeg" width="160"></a> | El motor, la polea y la correa, vistos por el agujero del plato. |
| <a href="Eagle/RPM3345/V1.0/PICS/15.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/15.jpeg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/16.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/16.jpeg" width="160"></a> | De costado: la placa debajo de la bandeja. |
| <a href="Eagle/RPM3345/V1.0/PICS/17.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/17.jpeg" width="160"></a> <a href="Eagle/RPM3345/V1.0/PICS/18.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/18.jpeg" width="160"></a> | La placa RPM3345 V1.0 montada y cableada. |
| <a href="Eagle/RPM3345/V1.0/PICS/20.jpeg"><img src="Eagle/RPM3345/V1.0/PICS/20.jpeg" width="160"></a> | Andando con un disco y el osciloscopio. |

## Protecciones y fallas

- **Relé en serie con el motor**, con dos condiciones para cerrar: la autorización del micro **y** el OK del control analógico.
- **Watchdog analógico**: una bomba de carga sobre PULSE. Sin latido, abre el relé.
- **Sobrecorriente**: shunt en el source del MOSFET, LM393 con enclavamiento. Abre el relé por hardware y avisa al micro.
- **Ninguna falla se recupera sola**: en falla se cortan el PWM y el relé en cada vuelta del lazo, hasta apagar el equipo.

El LED de error repite N parpadeos (250 ms / 250 ms) con 2,5 s de pausa. El mismo número viaja en el frame `FLT`.

| N | Falla | Condición |
|---|---|---|
| 1 | Fusible | Fusible de la rama del motor abierto |
| 2 | Sobrecorriente | OVRC del LM393 enclavado |
| 3 | Plato quieto | Sin pulsos del hall durante 3 s |
| 4 | Sobrevelocidad | Alerta con la vuelta ≥ 48 RPM; falla con ≥ 49 una vuelta después. Causa probable: MOSFET en corto |
| 5 | Subvelocidad | Más de 15 % lento durante 20 s |

## Comunicación

38400 8N1. Solo con el jumper DEBUG puesto.

```
START (FE FE) | CMD | LONGITUD | DATOS (texto) | CHKSUM | END (FF FF)
CHKSUM = XOR de CMD, LONGITUD y DATOS
```

El micro manda un `TLM` cada 500 ms y uno por imán. La PC contesta `OK`, o un comando en su lugar: los comandos van en el turno de la PC. Si el checksum da mal se contesta `NAK`, y el micro reintenta 3 veces.

**Campos del TLM:** ms, estado, velocidad, imán, vuelta (µs), tramo (µs), duty (8.8 sobre 255), vuelta del PI (µs), estado de la huella, alerta de sobrevelocidad.

| Comando | Uso |
|---|---|
| `GETONE nombre` / `GETALL` | Lee parámetros (contesta `PAR nombre,valor`) |
| `SET nombre,valor` | Cambia un parámetro y lo graba en EEPROM |
| `RUN` / `STOP` | Arranca / para el motor |
| `SPEED 33` / `SPEED 45` | OK si coincide con el interruptor; si no, `ERR,STATE` |
| `CAL` | Calibra de nuevo la huella (~1 min, sin tocar el plato) |
| `DEFAULTS` | Vuelve los parámetros a los de fábrica |

| Parámetro | Rango | Default |
|---|---|---|
| `RPM33` / `RPM45` | 30,000–36,000 / 42,000–48,000 | 33,333 / 45,000 |
| `MAGNETS` | 1–12 | 8 |
| `DUTY33` / `DUTY45` | 0–255 (cuentas) | 80 / 109 |
| `KP` / `KI` | 0–10000 | 1200 / 150 |

## Herramientas de PC

Requieren Python 3 y pyserial.

- **[sources/PC/monitor.py](sources/PC/monitor.py)**: monitor interactivo. `python monitor.py COM3`.
  - Muestra los frames traducidos y el duty en %.
  - Ctrl+E: escribir un comando. Ctrl+L: mostrar el latido. Ctrl+K: ver los bytes.
  - Ctrl+R: graba la captura en `captura.csv`, con M para marcar un instante.
  - Teclas de prueba del protocolo: checksum mal, frame cortado, NAK a todo, sin respuesta.

  Pantalla inicial y latido con un disco a 33⅓:

  ![Pantalla inicial del monitor](Eagle/RPM3345/V1.0/PICS/monitor.png)

  ![Latido del monitor](Eagle/RPM3345/V1.0/PICS/monitor_tlm.png)

## Compilar y grabar

Con el toolchain AVR de Microchip Studio 7:

```
cd sources
avr-gcc -mmcu=atmega328p -Os -Wall -Wextra -std=gnu99 main.c serial.c isrs.c functions.c eeprom.c control.c pwm.c -o main.elf
avr-objcopy -O ihex -R .eeprom main.elf COD_TEST/HEX/main.hex
```

Se graba por ISP con un STK500, sin bootloader, con el micro sobre cristal externo de 16 MHz. Al primer arranque sin huella válida, calibra solo (~1 min).

## Estructura del repositorio

```
├── sources/            firmware en C (ATmega328P)
│   ├── PC/             monitor.py
│   ├── COD_TEST/       pruebas sueltas y HEX
│   └── docs/           pseudocódigo
│       └── diagramas/  diagramas de flujo (draw.io), uno por módulo
└── Eagle/RPM3345/V1.0/ esquema, placa (PDF y Eagle) y lista de partes
    └── PICS/           fotos, videos, gráficos y capturas del monitor
```

| Archivo del firmware | Contenido |
|---|---|
| `main.c` | Solo el esqueleto del lazo |
| `main.h` / `macros.h` | Puertos, valores fijos / macros |
| `control.c` | Lazo, huella, fallas, LED, relé |
| `pwm.c` | PWM del motor |
| `isrs.c` | ISR del hall, del tick y del PWM |
| `serial.c` | Protocolo y comandos |
| `eeprom.c` | Parámetros y huella con CRC |
| `functions.c` | Funciones compartidas |

## Estado

- Versión V0.5.3.0, funcionando en la bandeja.
- **En desarrollo**: LED fijo mientras calibra (hoy parpadea 1 s / 1 s).
- **Pendiente**: medición de wow con el tono del disco patrón por ADC4 (la entrada AUDIO está en la placa; el código no).

## Caso real

Detecté que una o dos veces me variaba la velocidad al escuchar un LP.
Le planteo la situacion a Claude y le dije que capturara todo lo que pasaba mientras escuchaba el LP. Me sugirió hacer un script con la posibilidad de apretar "M" cuando sintiera la variacion (de este script surgio la posibilidad de exportar a CSV desde el monitor)
Y luego de analizar y hacer pruebas detectamos que el problema era mecanico. Y efectivamente era mecanico (mal ajustado el motor, se torcia y la correa se me montaba en el reborde de la polea y se bajaba)

Un lado de LP a 33⅓, antes y después de corregir la correa, que se montaba sobre el reborde de la polea del motor:

![Antes y después de la correa](Eagle/RPM3345/V1.0/PICS/antes_despues.png)

Diseñado por Fabián Traczuk con Claude Code como asistente: diagramas, pseudocódigo, firmware y ensayos.

## Licencia

[MIT](LICENSE)

## Cómo se hizo

Les cuento que toda esta solución la hice gracias a la colaboración de Anthropic Claude, que me ayudó con la intensidad de los cálculos, me detectó errores y me aconsejó ajustes que a esta altura de mi vida (tengo 58 años) no tengo la más mínima gana de hacer en papel. Yo le especifiqué en detalle todo lo que quería hacer y cómo lo quería hacer, y Claude acató mis instrucciones colaborando al pie de la letra (con alguna que otra puteada, pero bueno... soy así). En cuanto al código, siempre le exigí que me mostrara primero el pseudocódigo para yo confirmarlo antes de que Claude codificara. Y así limamos diferencias y asperezas, ¡y terminamos haciendo un producto genial!

## How it was made

I'd like to share that this whole solution was made possible thanks to the collaboration of Anthropic's Claude, which helped me with the heavy calculations, caught my mistakes and suggested adjustments that, at this point in my life (I'm 58), I have absolutely no desire to work out on paper. I specified in detail everything I wanted to do and how I wanted it done, and Claude followed my instructions to the letter (with the occasional cussing from me, but well... that's who I am). As for the code, I always required it to show me the pseudocode first so I could approve it before Claude wrote any code. That's how we ironed out our differences and rough edges, and we ended up building a great product!
