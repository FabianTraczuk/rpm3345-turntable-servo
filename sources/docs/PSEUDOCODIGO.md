# Pseudocódigo

Una sección por rutina, igual que las hojas de `diagramas/flujos_<modulo>.drawio` (un archivo por `.c`).

**Origen (2026-10-16):** la capa serial y sus dependencias (`functions`, `eeprom`, `ISR_tick`) se trajeron de INVERTER_12_220, limpias de lo propio del inversor. Los "Estado: aprobado, probado" de cada sección son de allá; acá está **todo a revisar** para este proyecto.

<span style="color:green">=============================================================</span>

## Declaraciones: estados, semáforos, globales y definiciones

Vale para todas las rutinas. Columna **Código**: ✔ ya existe en el firmware traído.

### Semáforo de la comunicación (`G_COMM_STATE_ISR`)

| Estado | Valor | Qué significa |
|---|---|---|
| `COMM_IDLE` | 0 | Libre: esperando el START |
| `COMM_ON_TX` | 1 | Transmitiendo |
| `COMM_ON_RX` | 2 | Llegó un 0xFE: posible START |
| `COMM_ON_FRAME` | 3 | START confirmado: guardando el frame |
| `COMM_READY` | 4 | Frame completo, esperando que el lazo lo atienda |

### Datos compartidos con ISR (`volatile`, sufijo `_ISR`)

**Un solo escritor por dato**: la ISR levanta la bandera, el lazo la baja. Todo dato de más de 1 byte se lee o escribe dentro de `ATOMIC_BLOCK` (macro de avr-libc que corta las interrupciones un instante): el AVR es de 8 bits y podría leer mitad vieja y mitad nueva.

| Dato | Tipo | Escribe | Lee | Archivo | Código |
|---|---|---|---|---|---|
| `G_MS_TICKS_ISR` | uint32 | `ISR_tick` | `f_get_ms`, `f_serial_rx_timeout`, `ISR_hall` | `isrs.c` | ✔ |
| `G_HALL_STAMP_ISR` | uint32, unidades de 4 µs (ms × TICKS_PER_MS + TCNT2) | `ISR_hall` | `f_control_period` | `isrs.c` | ✔ |
| `G_HALL_NEW_ISR` | bandera | `ISR_hall` (sube) / `f_control_period` (baja) | `f_control_period` | `isrs.c` | ✔ |
| `G_PWM_INT_ISR` / `G_PWM_FRAC_ISR` | uint8 / uint8 | `f_pwm_set_duty` (los dos juntos, en `ATOMIC_BLOCK`) | `ISR_pwm` | `isrs.c` | ✔ |
| `G_PWM_ACC_ISR` | uint8 | `ISR_pwm` | `ISR_pwm` | `isrs.c` | ✔ |
| `G_COMM_STATE_ISR` | uint8 | Lazo e ISR, cada uno sus transiciones | Serial | `serial.c` | ✔ |
| `G_COMM_BUFFER_ISR` | 128 bytes | ISR RX y lazo (RX); lazo (TX) | ISR registro vacío (TX), lazo (RX) | `serial.c` | ✔ |
| `G_COMM_INDEX_ISR` | uint8 | ISR RX / ISR registro vacío | — | `serial.c` | ✔ |
| `G_COMM_LENGTH_ISR` | uint8 | Lazo (`f_serial_start_tx`) | ISR registro vacío | `serial.c` | ✔ |
| `G_COMM_RX_STAMP_ISR` | uint32 | `ISR_rx` (ms de cada byte) | `f_serial_rx_timeout` | `serial.c` | ✔ |

### Globales del lazo (sin `_ISR`)

| Global | Tipo | Qué es | Archivo | Código |
|---|---|---|---|---|
| `G_DEBUG` | uint8 | 1 si el jumper de DEBUG estaba puesto al arrancar | `main.c` | ✔ |
| `G_STATE` | uint8 | Estado del equipo (`ST_*`) = bit de la máscara `SM_*`. Arranca en `ST_STOP` | `control.c` | ✔ |
| `G_SPEED_NOW` | uint8 | Velocidad de ahora, 33 o 45. Al encender = la del interruptor (2026-10-21; antes `START_SPD`) | `control.c` | ✔ |
| `G_FAULT_CODE` | uint8 (char) | Código de la falla; 0 = ninguna | `control.c` | ✔ |
| `G_FAULT_FLT_NEW` | uint8 | 1 = hay que mandar el `FLT` de `G_FAULT_CODE` (lo baja `f_serial_telemetry`) | `control.c` | ✔ |
| `G_PULSE_MS` | uint32 | ms de la última conmutación de PULSE | `control.c` | ✔ |
| `G_HALL_RING [HALL_RING_SIZE]` | uint32 | Última marca de cada imán (4 µs) | `control.c` | ✔ |
| `G_HALL_INDEX` | uint8 | Imán que va a pasar ahora (0 a MAGNETS − 1) | `control.c` | ✔ |
| `G_HALL_PULSES` | uint8 | Pulsos registrados hasta completar la primera vuelta | `control.c` | ✔ |
| `G_HALL_PREV_STAMP` | uint32 | Marca del imán anterior (4 µs), para el tramo | `control.c` | ✔ |
| `G_HALL_PERIOD` | uint32 | Vuelta completa desde el último imán, en µs | `control.c` | ✔ |
| `G_HALL_SEGMENT` | uint32 | Tramo desde el imán anterior, en µs | `control.c` | ✔ |
| `G_HALL_MAGNET` | uint8 | Número de imán del último período (por orden de llegada) | `control.c` | ✔ |
| `G_HALL_PERIOD_NEW` | uint8 | 1 = hay un período para el TLM (lo baja `f_serial_telemetry`) | `control.c` | ✔ |
| `G_CTRL_NEW` | uint8 | 1 = hay una vuelta nueva para el PI (la sube `f_control_period`, la baja `f_control_update`) | `control.c` | ✔ |
| `G_CTRL_TARGET` | uint32 | Vuelta objetivo de la velocidad actual, en µs | `control.c` | ✔ |
| `G_CTRL_INTEGRAL` | int32 | Integral del PI en 16.16 (1/65536 de cuenta de duty). Arranca en el duty de partida | `control.c` | ✔ |
| `G_PWM_DUTY` | uint16 | Duty que está saliendo, en 8.8, para el TLM | `pwm.c` | ✔ |
| `G_CTRL_FF [2]` | int32 | Duty de partida aprendido de 33 y 45, 16.16; 0 = tomarlo de la EEPROM (`DUTY33` / `DUTY45`) | `control.c` | ✔ |
| `G_CTRL_MEASURE` | int32 | Vuelta para el PI, µs: imán a imán con la huella, o la vuelta entera | `control.c` | ✔ |
| `G_CTRL_STARTUP_N` | uint8 | Mediciones en `ST_STARTUP`, para el plazo | `control.c` | ✔ |
| `G_FP [HALL_RING_SIZE]` | int16 | Huella de cada imán físico, Q15: desvío de MAGNETS × tramo respecto de la vuelta | `control.c` | ✔ |
| `G_FP_STATE` | uint8 | `FP_NONE`, `FP_CAL`, `FP_ID`, `FP_LOCKED` | `control.c` | ✔ |
| `G_FP_OFFSET` | uint8 | Imán físico = imán de llegada + `G_FP_OFFSET` | `control.c` | ✔ |
| `G_CAL_N` | uint16 | Calibración: muestras en la ventana | `control.c` | ✔ |
| `G_CAL_SUM [2][HALL_RING_SIZE]` | int32 | Calibración: suma de cada imán en cada mitad | `control.c` | ✔ |
| `G_FP_SAMPLE [HALL_RING_SIZE]` | int16 | Muestras de la vuelta en curso: por orden de llegada en la identificación, por imán físico en el hall errático | `control.c` | ✔ |
| `G_ID_N` | uint8 | Identificación: muestras de la vuelta en curso | `control.c` | ✔ |
| `G_ID_LAST` | uint8 | Identificación: rotación de la vuelta anterior; `ID_NONE` = ninguna | `control.c` | ✔ |
| `G_HALL_LAST_MS` | uint32 | ms del último pulso del hall, para la falla P | `control.c` | ✔ |
| `G_OVER_ALERT` | uint8 | 1 = alerta de sobrevelocidad (una vuelta pasó `OVER_ALERT_RPM`); va en el TLM | `control.c` | ✔ |
| `G_OVER_N` | uint8 | Sobrevelocidad: mediciones desde la última evaluación, hasta una vuelta | `control.c` | ✔ |
| `G_FAULT_PERIOD_NEW` | uint8 | 1 = vuelta nueva para la sobrevelocidad (la sube `f_control_period`, la baja `f_control_faults`) | `control.c` | ✔ |
| `G_UNDER_ON` / `G_UNDER_T0` | uint8 / uint32 | Falla L: la condición está y desde qué ms | `control.c` | ✔ |
| `G_LED_MODE` / `G_LED_COUNT` | uint8 / uint8 | LERR: dibujo actual (`LED_*`) / medios parpadeos que faltan de la serie | `control.c` | ✔ |
| `G_LED_T0` / `G_LED_WAIT` | uint32 / uint16 | LERR: ms del último cambio / ms hasta el próximo | `control.c` | ✔ |
| `G_LOCK_N` / `G_LOCK_BAD` | uint8 / uint8 | Hall errático: muestras de la vuelta / vueltas seguidas que no coinciden | `control.c` | ✔ |
| `G_COMM_LAST_FRAME` / `G_COMM_LAST_LENGTH` | 128 bytes / uint8 | Copia del último frame transmitido, para reintentos ante `NAK` | `serial.c` | ✔ |
| `G_COMM_WAITING` | uint8 | 1 = mandó algo no terminal y espera respuesta | `serial.c` | ✔ |
| `G_COMM_RETRIES` | uint8 | Reintentos ya hechos ante `NAK` | `serial.c` | ✔ |
| `G_COMM_TX_T0` | uint32 | ms en que se mandó lo que se espera | `serial.c` | ✔ |
| `G_HEARTBEAT_T0` | uint32 | ms del último TLM (latido o período) | `serial.c` | ✔ |
| `G_GETALL_INDEX` | uint8 | Parámetro que va por el `GETALL`; `GETALL_OFF` = ninguno | `serial.c` | ✔ |
| `G_PARAMS [PARAM_COUNT]` | int32 | Los parámetros en RAM, en unidades de su resolución | `eeprom.c` | ✔ |
| `G_EEPROM_BAD` | uint8 | 1 = la EEPROM estaba vacía o corrupta y se cargaron defaults | `eeprom.c` | ✔ |

### Definiciones (`main.h`)

| Definición | Valor | Qué es | Código |
|---|---|---|---|
| `F_CPU` | 16000000 | Cristal de 16 MHz | ✔ |
| `TICKS_PER_MS` | 250 | Pasos del Timer2 por ms (prescaler 64, uno cada 4 µs) | ✔ |
| `HALL_RING_SIZE` | 12 | Máximo de imanes (el rango de `MAGNETS`) | ✔ |
| `CIN_*` / `COUT_*` | PD0 / PD1 | RX y TX del USART, vía MAX232 | ✔ |
| `DEBUG_*` | PD5 | Jumper de DEBUG a masa (entrada, pull-up interno) | ✔ |
| `FUSE_*` | PB2 | Entrada: fusible | ✔ |
| `PULSE_*` / `AUDIO_*` / `LERR_*` | PC0 / PC4 / PC5 | Latido al watchdog analógico / tono del disco patrón al ADC4 / LED de error | ✔ |
| `SW_RPM_*` | PC3 | Interruptor 33/45 a masa: cerrado = 33, abierto = 45 (entrada con pull-up; R40 10k y RC por hardware). Era pulsador hasta 2026-10-21 | ✔ |
| `OVRC_*` / `HALL_*` | PD2 (INT0) / PD3 (INT1) | Entradas: sobrecorriente / sensor hall | ✔ |
| `RELAY_*` / `PWMO_*` / `LED_RPM_*` | PD4 / PD6 (OC0A) / PD7 | Salidas: autorización del relé / PWM del motor / LED de velocidad | ✔ |
| `RELAY_OFF` / `RELAY_ON` | 0 / 1 | `mode` de `f_rele_onoff` | ✔ |
| `ORIGIN_BOOT` / `ORIGIN_FAULT` | 0 / 1 | `origin` de `f_rele_onoff`: fin de la inicialización / entrada en falla | ✔ |
| `FAULT_1_FUSE` / `FAULT_2_OVERCURRENT` | 1 / 2 | Códigos de falla: fusible quemado / sobrecorriente. El número es la cantidad de parpadeos de LERR y viaja en el `FLT`; el monitor lo traduce (era `FAULT_FUSE` '1') | ✔ |
| `BOOT_WAIT` | 2000 ms | Al arrancar, antes que nada: que el ruido del encendido no entre en las interrupciones | ✔ |
| `BAUD_RATE` | 38400 | 8N1 | ✔ |
| `COMM_BUFFER_SIZE` | 128 | Buffer único de RX y TX | ✔ |
| `COMM_MAX_DATA` | 121 | Máximo de DATOS por frame | ✔ |
| `COMM_BYTE_TIMEOUT` | 20 ms | Sin bytes con un frame a medias: se descarta | ✔ |
| `COMM_ANSWER_TIMEOUT` | 200 ms | Esperando respuesta: después se asume que no hay PC | ✔ |
| `COMM_RETRIES` | 3 | Reintentos ante `NAK` | ✔ |
| `HEARTBEAT_TIME` | 500 ms | Entre latidos | ✔ |
| `COMM_*` | 0 a 4 | Estados del semáforo (arriba) | ✔ |
| `CMD_*` | 0x01 a 0x0F | Códigos de comando | ✔ |
| `CMD_LAST` | `CMD_DEFAULTS` | Último de la tabla de comandos | ✔ |
| `RES_*` | `NONE` 0, `OK` 1, `ERR_SYNTAX` 2, `ERR_NAME` 3, `ERR_RANGE` 4, `ERR_STATE` 5, `ERR_CMD` 6 | Lo que devuelve cada `f_cmd_*` | ✔ |
| `ST_*` | `STARTUP` 0, `RUN` 1, `STOP` 2, `FAULT` 3 | Estados del equipo (`G_STATE`), a definir con `control` | ✔ |
| `SM_*` | `STARTUP` 0x01, `RUN` 0x02, `STOP` 0x04, `FAULT` 0x08, `ALL` 0x0F | Máscara de estados de la tabla de comandos | ✔ |
| `PARAM_COUNT` | 8 (era 6) | Filas de `PARAM_TABLE`. Al cambiar, la EEPROM vuelve a los defaults | ✔ |
| `PARAM_NAME_SIZE` / `PARAM_TEXT_SIZE` | 10 / 24 | Nombre más largo + 0 / texto `nombre,valor` | ✔ |
| `P_START_SPD` / `P_RPM33` / `P_RPM45` / `P_MAGNETS` | 0 / 1 / 2 / 3 | Índices en `PARAM_TABLE`. Se agregan a medida que se usan. `START_SPD` sin uso desde el interruptor (2026-10-21): queda en la tabla para no correr la EEPROM | ✔ |
| `P_DUTY33` / `P_DUTY45` | 4 / 5 | Duty de partida para 33 y 45 (0 a 255): se ajustan con `SET` y quedan en EEPROM (2026-10-20). Defaults 80 y 109, los del ajuste con la correa nueva (etapa B; eran 63 y 93) | ✔ |
| `P_KP` / `P_KI` | 6 / 7 | Ganancias del PI (0 a 10000). Defaults 1200 y 150: probados sin WOW propio (2026-10-20); 4500/800 oscila. Se ajustan con `SET` | ✔ |
| `PWM_DUTY_MAX` | 0xFF00 | Duty máximo en 8.8: 255,0 (con la parte entera en 255 la fracción es 0) | ✔ |
| `CTRL_SHIFT` | 8 | Corrimiento de los productos error × KP y error × KI | ✔ |
| `CTRL_ERROR_MAX` | 100000 µs | Recorte del error: × 10000 entra en int32 | ✔ |
| `CTRL_LOCK_SHIFT` | 5 | Ventana de `ST_STARTUP` a `ST_RUN`: \|error\| < vuelta objetivo / 32 (3,1 %) | ✔ |
| `CTRL_STARTUP_REVS` | 2 | Vueltas máximas en `ST_STARTUP`: después entra el PI igual | ✔ |
| `CTRL_REV_SHIFT` | 2 | Sin los imanes identificados (mide la vuelta entera, más lenta): KP y KI / 4 | ✔ |
| `FP_DEV_MAX` | 65000 µs | Recorte del desvío de la huella: << 15 entra en int32 | ✔ |
| `FP_MAX` | 1000 | Recorte de una muestra de huella (Q15, 3 %) | ✔ |
| `FP_NONE` / `FP_CAL` / `FP_ID` / `FP_LOCKED` | 0 / 1 / 2 / 3 | Estados de la huella: sin cargar / calibrando / identificando / identificados | ✔ |
| `CAL_SETTLE_REVS` / `CAL_REVS` | 5 / 32 | Calibración: vueltas de asentamiento / vueltas promediadas en dos mitades | ✔ |
| `CAL_TOL` | 32 | Calibración: diferencia máxima entre mitades por imán (Q15, ~0,1 %) | ✔ |
| `CAL_UNIQUE` | 100 | Calibración: desvío medio mínimo contra cada rotación (Q15, ~0,3 %) | ✔ |
| `ID_MAX` | 80 | Identificación: desvío medio máximo con la rotación correcta (Q15, ~0,25 %) | ✔ |
| `ID_NONE` | 0xFF | Identificación: sin candidato de la vuelta anterior | ✔ |
| `CMD_CAL` | 0x10 | Calibrar la huella de los imanes. `CMD_LAST` pasa a ser `CMD_CAL` | ✔ |
| `FAULT_3_STOPPED` / `FAULT_4_OVERSPEED` / `FAULT_5_UNDERSPEED` | 3 / 4 / 5 | Códigos de falla: plato quieto (P) / sobrevelocidad (H, causa probable: MOSFET en corto) / subvelocidad (L) | ✔ |
| `LED_ON_TIME` / `LED_OFF_TIME` / `LED_PAUSE_TIME` | 250 / 250 / 2500 ms | LERR en falla: parpadeo prendido / apagado / pausa entre series | ✔ |
| `LED_OFF` / `LED_CAL` / `LED_FAULT` | 0 / 1 / 2 | Dibujos de LERR | ✔ |
| `FAULT_P_TIME` | 3000 ms | Falla P: sin pulsos del hall este tiempo | ✔ |
| `FAULT_L_TIME` | 20000 ms | Falla L: tiempo que se tiene que sostener (más de 20 s es falla; el cepillado del disco no la dispara) | ✔ |
| `OVER_ALERT_RPM` / `OVER_FAULT_RPM` | 48000 / 49000 | Falla H: umbrales fijos por encima de la máxima (45), en milésimas de RPM: alerta / falla | ✔ |
| `FAULT_SPEED_PCT` | 15 | Falla L: % de velocidad de menos | ✔ |
| `LOCK_MAX` | 250 | Hall errático: desvío medio máximo contra la huella (Q15, ~0,75 %, el triple de `ID_MAX` para que el cepillo no lo dispare) | ✔ |
| `LOCK_BAD_REVS` | 2 | Hall errático: vueltas seguidas que no coinciden para volver a identificar | ✔ |
| `PARAM_NONE` | 0xFF | `f_param_find` no lo encontró | ✔ |
| `GETALL_OFF` | 0xFF | No hay `GETALL` en curso | ✔ |
| `PF_CHOICE` / `PF_STOP` | marcas de la fila | Solo valen min o max / solo con el PWM parado | ✔ |

### Macros (`macros.h`)

| Macro | Qué hace | Código |
|---|---|---|
| `M_CONFIG_PORTS` | Puertos: DEBUG y SW_RPM con pull-up; FUSE, HALL y OVRC entrada sin pull-up; PWMO, RELAY y PULSE en bajo; LERR en alto; LED_RPM salida | ✔ |
| `M_DEBUG_JUMPER` | Vale 1 si el jumper de DEBUG está puesto | ✔ |
| `M_CONFIG_USART` | 38400 baudios, 8N1 | ✔ |
| `M_ENABLE_USART` / `M_DISABLE_USART` | Prende / apaga transmisor y receptor | ✔ |
| `M_USART_SEND (byte)` | Escribe un byte en el registro de envío (UDR0) | ✔ |
| `M_USART_READ` | Lee el byte recibido (UDR0) | ✔ |
| `M_USART_FLUSH` | Vacía el receptor: lee y descarta mientras haya bytes sin leer | ✔ |
| `M_ENABLE_RX_INT` / `M_DISABLE_RX_INT` | Interrupción por byte recibido | ✔ |
| `M_ENABLE_EMPTY_DATA_INT` / `M_DISABLE_EMPTY_DATA_INT` | Interrupción por registro de envío vacío | ✔ |
| `M_ENABLE_TX_DONE_INT` / `M_DISABLE_TX_DONE_INT` | Interrupción por transmisión completa | ✔ |
| `M_CONFIG_TIMER_2` | CTC, OCR2A = 249, interrupción por comparación (tick de 1 ms) | ✔ |
| `M_ENABLE_TIMER_2` / `M_DISABLE_TIMER_2` | Arranca (prescaler 64) / para el Timer2 | ✔ |
| `ISR_empty_data`, `ISR_tx_done`, `ISR_rx`, `ISR_tick` | Alias a `USART_UDRE_vect`, `USART_TX_vect`, `USART_RX_vect`, `TIMER2_COMPA_vect` | ✔ |
| `ISR_hall` | Alias a `INT1_vect` | ✔ |
| `M_CONFIG_HALL` / `M_ENABLE_HALL` | INT1 por flanco de subida, baja el flag viejo / habilita INT1 | ✔ |
| `M_TIMER2_COUNT` / `M_TIMER2_PENDING` | TCNT2 / flag OCF2A (el tick pasó y `ISR_tick` todavía no corrió) | ✔ |
| `M_SW_RPM_CLOSED` | Vale 1 si el interruptor 33/45 está cerrado (era `M_SW_RPM_PRESSED`) | ✔ |
| `M_SW_RPM_SPEED` | Velocidad que marca el interruptor: cerrado 33, abierto 45 | ✔ |
| `M_FUSE_OK` | Vale 1 si FUSE está en alto (fusible sano) | ✔ |
| `M_OVRC_FAULT` | Vale 1 si OVRC está en alto (sobrecorriente, enclavada por el LM393) | ✔ |
| `M_LERR_ON` / `M_LERR_OFF` | LED de error: LERR en bajo (prende) / en alto (apaga) | ✔ |
| `M_PULSE_TOGGLE` | Conmuta PULSE (latido al watchdog analógico) | ✔ |
| `M_LED_RPM (speed)` | 33: LED_RPM en 1; 45: en 0 | ✔ |
| `M_RELAY_ALLOW` / `M_RELAY_DENY` | Autorización del relé en 1 / en 0 | ✔ |
| `M_CONFIG_TIMER_0` | Fast PWM 8 bits, duty 0, salida desconectada | ✔ |
| `M_ENABLE_TIMER_0` | Sin prescaler: 62,5 kHz | ✔ |
| `M_PWM_DUTY (duty)` | OCR0A | ✔ |
| `M_ENABLE_PWM_OUT` / `M_DISABLE_PWM_OUT` | Conecta OC0A al pin / lo desconecta, PWMO en bajo | ✔ |
| `ISR_pwm` | Alias a `TIMER0_OVF_vect` | ✔ |
| `M_ENABLE_PWM_INT` | Interrupción por desborde del Timer0 (TOIE0) | ✔ |
| `M_RPM_TO_PERIOD (rpm)` | Vuelta en µs de `rpm` en milésimas: 60.000.000.000 / rpm, en dos pasos de 32 bits (cociente y resto de 600.000.000 / rpm, × 100) | ✔ |
| `M_CLAMP (x, lo, hi)` | `x` recortado entre `lo` y `hi` | ✔ |
| `M_SPEED_INDEX (speed)` | Índice de cada velocidad en las tablas: 33 → 0, 45 → 1 | ✔ |

<span style="color:green">=============================================================</span>

## main

Hoja `main`. Archivo `main.c`. Estado: **modificada (2026-10-19): orden de arranque de Fabián y fusible**, probada.

```
INICIO main
    _delay_ms (BOOT_WAIT) // que el ruido del encendido no entre en las interrupciones
    M_CONFIG_PORTS // DEBUG y SW_RPM con pull-up, FUSE y HALL entrada, PWMO, RELAY y PULSE en bajo, LERR en alto (apagado), LED_RPM (modificado)
    f_eeprom_load // parámetros a RAM, siempre
    M_CONFIG_TIMER_2, M_ENABLE_TIMER_2 // tick de 1 ms
    M_CONFIG_HALL, M_ENABLE_HALL // INT1 flanco de subida (agregado 2026-10-20)
    G_SPEED_NOW = M_SW_RPM_SPEED // la posición del interruptor (2026-10-21)
    M_LED_RPM (G_SPEED_NOW)
    f_pwm_init // Timer0 andando, duty 0, salida desconectada
    G_DEBUG = 0
    si M_DEBUG_JUMPER
        G_DEBUG = 1
        f_serial_init
    f_control_fuse // fusible: antes de arrancar y de autorizar (agregado 2026-10-19)
    f_control_overcurrent // sobrecorriente: antes de arrancar y de autorizar (agregado 2026-10-20)
    f_control_start // arranca el motor en G_SPEED_NOW; en falla, no
    f_rele_onoff (RELAY_ON, ORIGIN_BOOT) // autoriza el relé; en falla, no (antes de sei, 2026-10-19)
    sei ()
    si G_DEBUG -> f_serial_send_ack // la PC se entera de que el micro está en línea
    para siempre
        f_control_heartbeat // latido al watchdog analógico
        f_control_period // vuelta y tramo de cada imán (agregado 2026-10-20)
        f_control_update // PI: corrige el duty con cada vuelta nueva (etapa B)
        f_control_faults // fallas P, H y L (agregado 2026-10-20)
        f_control_led // LED de error por parpadeos (agregado 2026-10-20)
        f_control_fuse // fusible (agregado 2026-10-19)
        f_control_overcurrent // sobrecorriente (agregado 2026-10-20)
        f_control_switch // interruptor 33/45 (2026-10-21)
        si G_DEBUG
            f_serial_rx_timeout // descarta un frame cortado (vuelve 2026-10-20)
            si G_COMM_STATE_ISR == COMM_READY
                cmd = f_serial_get_command
                si cmd != 0 -> f_serial_process_cmd (cmd) // el OK de la PC baja G_COMM_WAITING
            f_serial_wait_for // sin respuesta en 200 ms: no hay PC, deja de esperar
            f_serial_telemetry // FLT o latido cada 500 ms
FIN main
```

- **Sin jumper** el USART no se prende; el motor y el pulsador andan igual.
- **En espera:** las demás protecciones (fallas P/H/L, sobrecorriente, hall errático) y el WOW: cada uno entra con su módulo.

<span style="color:green">=============================================================</span>

## f_serial_init

Hoja `f_serial_init`. Archivo `serial.c`. Estado: **aprobado** (con `M_USART_FLUSH`).

La llama `main` solo si el jumper de DEBUG está puesto. Corre antes de `sei()`.

```
INICIO f_serial_init
    M_CONFIG_USART // 38400 baudios, 8N1
    vaciar el buffer
        G_COMM_INDEX_ISR = 0
        G_COMM_LENGTH_ISR = 0
    G_COMM_STATE_ISR = COMM_IDLE
    M_ENABLE_USART // prende transmisor y receptor
    M_USART_FLUSH // vacía el receptor: lee y descarta todo byte que haya quedado
    M_ENABLE_RX_INT // interrupción por byte recibido (vuelve 2026-10-20)
FIN f_serial_init
```

- **Orden:** primero el USART configurado; después buffers y semáforo; recién al final se prende el USART y la interrupción de RX. El primer byte que llegue ya encuentra todo listo.
- **`M_USART_FLUSH` (modificación):** un `jmp 0` no borra los registros del USART. Si quedó un byte sin leer, su flag sigue levantado y en el `sei()` la interrupción se dispara al instante. Visto en el banco: el micro quedaba reiniciándose para siempre sin mandar el `OK`.
- **No se habilitan acá** `M_ENABLE_EMPTY_DATA_INT` ni `M_ENABLE_TX_DONE_INT`: se prenden en `f_serial_send`, solo cuando hay algo para mandar.
- **Pines:** no hace falta configurar CIN/COUT. Al prender el USART, PD0 y PD1 pasan a manejarlos el receptor y el transmisor.

**Un solo buffer para RX y TX**: el protocolo es por turnos, nunca se transmite y se recibe a la vez.

**Copia para reintentos:** la respuesta que llega pisa el buffer. Por eso, al transmitir, el frame se copia a `G_COMM_LAST_FRAME` (128 bytes, solo la usa el lazo: sin `_ISR`) y su largo a `G_COMM_LAST_LENGTH`. Ante un `NAK` se vuelve a cargar esa copia en el buffer y se retransmite **idéntico**.

<span style="color:green">=============================================================</span>

## f_serial_send_ack

Hoja `f_serial_send_ack`. Archivo `serial.c`. Estado: **aprobado.**

Manda el `OK`. Se puede llamar en cualquier momento: al arrancar, o como respuesta a un frame recibido. Con el protocolo de turnos (half duplex) nunca se recibe en medio de una transmisión: no hace falta chequear nada.

```
INICIO f_serial_send_ack
    copiar ACK_FRAME (flash) a G_COMM_BUFFER_ISR // 7 bytes
    f_serial_start_tx (7)
FIN f_serial_send_ack
```

<span style="color:green">=============================================================</span>

## f_serial_start_tx (largo)

Hoja `f_serial_start_tx`. Archivo `serial.c`. Estado: **aprobado.**

Lo común a todo envío. La usan `f_serial_send_ack` y `f_serial_send`.

```
INICIO f_serial_start_tx (largo)
    copiar G_COMM_BUFFER_ISR a G_COMM_LAST_FRAME // para reintentos ante NAK
    G_COMM_LAST_LENGTH = largo
    G_COMM_LENGTH_ISR = largo
    G_COMM_INDEX_ISR = 0
    G_COMM_STATE_ISR = COMM_ON_TX
    M_ENABLE_EMPTY_DATA_INT // desde acá la ISR de registro vacío saca los bytes sola
FIN f_serial_start_tx
```

<span style="color:green">=============================================================</span>

## ISR_empty_data

Hoja `ISR_empty_data`. Archivo `isrs.c`. Estado: **aprobado.**

Se dispara cada vez que el registro de envío del USART queda vacío. La habilita `f_serial_start_tx`.

```
INICIO ISR_empty_data
    si G_COMM_INDEX_ISR < G_COMM_LENGTH_ISR
        M_USART_SEND (G_COMM_BUFFER_ISR [G_COMM_INDEX_ISR])
        G_COMM_INDEX_ISR++
    si no // ya se cargó el último byte
        M_DISABLE_EMPTY_DATA_INT
        M_ENABLE_TX_DONE_INT
FIN ISR_empty_data
```

- **Por qué dos ISR:** registro vacío no significa que el byte salió por el cable: todavía se está desplazando. El semáforo pasa a `COMM_IDLE` recién en `ISR_tx_done`, con el frame entero afuera.

<span style="color:green">=============================================================</span>

## ISR_tx_done

Hoja `ISR_tx_done`. Archivo `isrs.c`. Estado: **aprobado.**

Se dispara cuando salió el último bit del último byte. La habilita `ISR_empty_data`.

```
INICIO ISR_tx_done
    M_DISABLE_TX_DONE_INT
    G_COMM_STATE_ISR = COMM_IDLE // la línea queda libre para que responda la PC
FIN ISR_tx_done
```

<span style="color:green">=============================================================</span>

## ISR_rx

Hoja `ISR_rx`. Archivo `isrs.c`. Estado: **aprobado.**

Se dispara con cada byte recibido. Lo lee siempre (eso baja el flag), y el semáforo le dice qué hacer con él.

```
INICIO ISR_rx
    byte = M_USART_READ
    G_COMM_RX_STAMP_ISR = G_MS_TICKS_ISR // ms de este byte, para el timeout
    según G_COMM_STATE_ISR
        COMM_IDLE:
            si byte == 0xFE -> G_COMM_STATE_ISR = COMM_ON_RX // posible inicio
        COMM_ON_RX:
            si byte == 0xFE // inicio confirmado
                G_COMM_STATE_ISR = COMM_ON_FRAME
                G_COMM_INDEX_ISR = 0
            si no
                G_COMM_STATE_ISR = COMM_IDLE // era basura
        COMM_ON_FRAME:
            G_COMM_BUFFER_ISR [G_COMM_INDEX_ISR] = byte
            G_COMM_INDEX_ISR++
            si G_COMM_INDEX_ISR == 2 y LONGITUD > COMM_MAX_DATA
                G_COMM_STATE_ISR = COMM_IDLE // longitud imposible
            si no, si G_COMM_INDEX_ISR == LONGITUD + 5 // CMD + LONGITUD + DATOS + CHKSUM + END
                si los dos últimos son 0xFF 0xFF
                    G_COMM_STATE_ISR = COMM_READY // frame completo
                si no
                    G_COMM_STATE_ISR = COMM_IDLE // END fuera de lugar
        COMM_ON_TX, COMM_READY:
            nada // el byte se descarta
FIN ISR_rx
```

- **Qué guarda:** después del START, todo: CMD (`[0]`), LONGITUD (`[1]`), DATOS, CHKSUM y los dos bytes del END. Total = LONGITUD + 5; con 121 de datos son 126 bytes, entra en el buffer de 128.
- **Cuenta, no busca:** un 0xFE o 0xFF dentro de los datos no confunde nada.
- **El CHKSUM no se verifica acá:** lo hace `f_serial_get_command` en el lazo. La ISR queda corta.
- **Timeout entre bytes (20 ms):** lo maneja el lazo con `f_serial_rx_timeout`, con el ms que la ISR anota en `G_COMM_RX_STAMP_ISR` (probado).

<span style="color:green">=============================================================</span>

## f_serial_rx_timeout

Hoja `f_serial_rx_timeout`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

La llama el lazo en cada vuelta, con el jumper de DEBUG. Si un frame quedó a medias y pasaron 20 ms sin bytes, descarta lo recibido.

```
INICIO f_serial_rx_timeout
    ATOMIC_BLOCK // corta las interrupciones unos pocos us
        si G_COMM_STATE_ISR == COMM_ON_RX o COMM_ON_FRAME
            si G_MS_TICKS_ISR - G_COMM_RX_STAMP_ISR >= COMM_BYTE_TIMEOUT
                G_COMM_STATE_ISR = COMM_IDLE // se descarta lo recibido
FIN f_serial_rx_timeout
```

- **Por qué `ATOMIC_BLOCK`:** el semáforo también lo escribe `ISR_rx`, y los dos ms son uint32. Así se leen enteros y nadie cambia el estado en el medio.
- **Por qué no `f_get_ms`:** adentro del bloque el contador ya se lee entero. `f_get_ms` sigue en espera.
- **A 38400 los bytes llegan cada 0,26 ms:** 20 ms de silencio es un frame cortado.

<span style="color:green">=============================================================</span>

## f_serial_get_command

Hoja `f_serial_get_command`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

La llama el lazo cuando `G_COMM_STATE_ISR == COMM_READY`. En RX el buffer arranca en el CMD: `[0]` CMD, `[1]` LONGITUD, `[2..]` DATOS, `[length + 2]` CHKSUM.

```
INICIO f_serial_get_command
    length = G_COMM_BUFFER_ISR [1]
    chk = XOR de G_COMM_BUFFER_ISR [0] a [length + 1] // CMD + LONGITUD + DATOS
    si chk != G_COMM_BUFFER_ISR [length + 2]
        f_serial_send_nak // llegó dañado
        devolver 0 // no es ningún CMD: el lazo no hace nada más
    devolver G_COMM_BUFFER_ISR [0] // el CMD; los DATOS quedan en el buffer
FIN f_serial_get_command
```

<span style="color:green">=============================================================</span>

## f_serial_process_cmd (cmd)

Hoja `f_serial_process_cmd`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

Despacha con la tabla de punteros a función `CMD_TABLE` (flash). El CMD es el índice: fila `cmd - 1`.

```
INICIO f_serial_process_cmd (cmd)
    si cmd == CMD_OK -> G_COMM_WAITING = 0 // si hay GETALL, sigue en f_cmd_ok 
    si no, si cmd != CMD_NAK -> f_serial_stop_wait // contestó otra cosa: corta también el GETALL
    si cmd == 0 o cmd > CMD_LAST
        res = RES_ERR_CMD
    si no
        leer la fila CMD_TABLE [cmd - 1] de la flash (pgm_read_word)
        si el bit G_STATE no está en la máscara de la fila -> res = RES_ERR_STATE (agregado 2026-10-08)
        si no -> res = función de la fila (&G_COMM_BUFFER_ISR [2], G_COMM_BUFFER_ISR [1])
    si res == RES_OK -> f_serial_send_ack
    si no, si res != RES_NONE -> f_serial_send_err (res)
    si G_COMM_STATE_ISR == COMM_READY // nadie transmitió
        G_COMM_STATE_ISR = COMM_IDLE // libera la recepción
FIN f_serial_process_cmd
```

- **Al final:** si se transmitió, el semáforo ya está en `COMM_ON_TX` y lo libera `ISR_tx_done`. Si no (terminales), se libera acá.
- **La espera:** todo lo que llega es la respuesta a lo que mandó el micro y termina la espera. Salvo el `NAK`: `f_cmd_nak` retransmite y sigue esperando.
- **Fila de `CMD_TABLE`:** `{ cmd, estados, función }`. Las columnas CMD y estados ya van; sus controles entran después.

<span style="color:green">=============================================================</span>

## f_serial_send_nak

Hoja `f_serial_send_nak`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

Igual que `f_serial_send_ack`, con `NAK_FRAME` en la flash: `FE FE 03 00 03 FF FF`.

```
INICIO f_serial_send_nak
    copiar NAK_FRAME (flash) a G_COMM_BUFFER_ISR // 7 bytes
    f_serial_start_tx (7)
FIN f_serial_send_nak
```

<span style="color:green">=============================================================</span>

## f_serial_send_err (res)

Hoja `f_serial_send_err`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

Ahora el frame lo arma `f_serial_send`; acá solo se trae el motivo de la flash.

```
INICIO f_serial_send_err (res)
    copiar ERR_TEXT [res - RES_ERR_SYNTAX] (flash) a text (local, 7 bytes), n = largo
    f_serial_send (CMD_ERR, text, n)
FIN f_serial_send_err
```

- **`ERR_TEXT`** (flash), en el orden de los `RES_ERR_*`: `SYNTAX`, `NAME`, `RANGE`, `STATE`, `CMD`.
- `ERR` es terminal: `f_serial_send` no deja al micro esperando.

<span style="color:green">=============================================================</span>

## f_cmd_* (esqueleto)

Hoja `f_cmd_esqueleto`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

Una por fila de `CMD_TABLE`, firma `uint8_t f_cmd_xxx (uint8_t *data, uint8_t length)`. En el esqueleto no hacen nada, solo devuelven:

| Función | Devuelve |
|---|---|
| `f_cmd_err` | `RES_NONE` (terminal) |
| `f_cmd_ok`, `f_cmd_set`, `f_cmd_getone`, `f_cmd_getall`, `f_cmd_defaults` | desarrolladas: ver sus secciones |
| `f_cmd_nak` | desarrollada: ver su sección |
| `f_cmd_invalid` (TLM, ADC, FLT, PAR) | `RES_ERR_CMD` |
| `f_cmd_reset` | `RES_OK` |
| `f_cmd_run`, `f_cmd_stop`, `f_cmd_speed` | desarrolladas (2026-10-08): ver su sección |

Cada una tiene su propia hoja cuando se desarrolle.

<span style="color:green">=============================================================</span>

## f_serial_send (cmd, data, length)

Hoja `f_serial_send`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

Arma el frame entero y lo transmite. `data` está en RAM. Quien llama verifica antes que la línea esté libre (`COMM_IDLE`).

```
INICIO f_serial_send (cmd, data, length)
    G_COMM_BUFFER_ISR [0] = G_COMM_BUFFER_ISR [1] = 0xFE // START
    G_COMM_BUFFER_ISR [2] = cmd
    G_COMM_BUFFER_ISR [3] = length
    copiar data [0 .. length - 1] a G_COMM_BUFFER_ISR [4..]
    G_COMM_BUFFER_ISR [4 + length] = XOR de G_COMM_BUFFER_ISR [2] a [3 + length] // CHKSUM
    G_COMM_BUFFER_ISR [5 + length] = G_COMM_BUFFER_ISR [6 + length] = 0xFF // END
    si cmd no es OK, ERR ni NAK // no terminal: espera respuesta
        G_COMM_WAITING = 1
        G_COMM_RETRIES = 0
        G_COMM_TX_T0 = f_get_ms ()
    f_serial_start_tx (length + 7)
FIN f_serial_send
```

<span style="color:green">=============================================================</span>

## f_serial_wait_for

Hoja `f_serial_wait_for`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

La llama el lazo en cada vuelta. **No bloquea**: solo vigila el plazo. La respuesta la atiende el lazo como cualquier frame, y ahí termina la espera.

```
INICIO f_serial_wait_for
    si G_COMM_WAITING y f_get_ms () - G_COMM_TX_T0 >= COMM_ANSWER_TIMEOUT
        f_serial_stop_wait // no hay PC: se sigue 
FIN f_serial_wait_for
```

<span style="color:green">=============================================================</span>

## f_serial_telemetry

Hoja `f_serial_telemetry`. Archivo `serial.c`. Estado: **aprobada (2026-10-20): vuelven los campos del hall**, probada.

Manda el `FLT` si lo pidió una falla; si no, el `TLM` con período cuando hay una vuelta nueva del hall, y si no, el latido cada 500 ms.

```
INICIO f_serial_telemetry
    si G_COMM_WAITING o G_COMM_STATE_ISR != COMM_IDLE -> volver // no se pisa nada
    si G_FAULT_FLT_NEW // cualquier falla: un solo camino
        G_FAULT_FLT_NEW = 0
        text = G_FAULT_CODE + ",ms" // número: 1 a 5 (fallas: era una letra)
        f_serial_send (CMD_FLT, text, largo)
        volver
    si G_HALL_PERIOD_NEW // (agregado 2026-10-20)
        G_HALL_PERIOD_NEW = 0
        period = 1
    si no, si f_get_ms () - G_HEARTBEAT_T0 >= HEARTBEAT_TIME
        period = 0 // latido
    si no -> volver
    G_HEARTBEAT_T0 = f_get_ms () // un TLM con período también cuenta como latido
    text = campos separados por coma, con f_format_fixed:
        1 ms ; 2 G_STATE ; 3 G_SPEED_NOW
        4 G_HALL_MAGNET* ; 5 G_HALL_PERIOD* (us) ; 6 G_HALL_SEGMENT* (us) // (agregado 2026-10-20)
        7 G_PWM_DUTY (8.8) ; 8 G_CTRL_MEASURE* (us) ; 9 G_FP_STATE // (etapa B)
        10 G_OVER_ALERT // (fallas)
        * solo si period; en el latido van vacíos
    f_serial_send (CMD_TLM, text, largo)
FIN f_serial_telemetry
```

- **`text` de 56 bytes:** 10 + 1 + 2 + 2 + 7 + 7 + 5 + 8 + 1 + 1 + 9 comas = 53.
- **Campo 10 (fallas):** la alerta de sobrevelocidad; el monitor muestra `ALERTA=SOBREVELOCIDAD` mientras dura.
- **Campos de la etapa B:** 7, el duty que está saliendo (el monitor lo muestra / 256); 8, la vuelta que usa el PI (el monitor la muestra como `RPM_IMAN`); 9, el estado de la huella (`HUELLA=SIN / CALIBRANDO / IDENTIFICANDO / OK`). 7 y 9 van también en el latido.
- **`FLT código,ms`**: lo pide la falla con `G_FAULT_FLT_NEW`; sale antes que cualquier `TLM`, cuando la línea está libre.
- **Sin recepción todavía:** cada `TLM` espera el `OK` hasta 200 ms. A 45 (un imán cada ~170 ms) se saltean algunos períodos: el que llega con la línea ocupada se pisa.
- **En el monitor:** RPM = 60.000.000 / vuelta; tramo % = tramo × 100 / vuelta.

<span style="color:green">=============================================================</span>

## f_cmd_nak

Hoja `f_cmd_nak`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

Llegó `NAK`: lo último que mandó el micro llegó dañado.

```
INICIO f_cmd_nak (data, length)
    si G_COMM_WAITING
        si G_COMM_RETRIES < COMM_RETRIES
            G_COMM_RETRIES++
            copiar G_COMM_LAST_FRAME a G_COMM_BUFFER_ISR // la respuesta ya pisó el buffer
            f_serial_start_tx (G_COMM_LAST_LENGTH) // idéntico
            G_COMM_TX_T0 = f_get_ms ()
        si no
            f_serial_stop_wait // se descarta el frame 
    devolver RES_NONE
FIN f_cmd_nak
```

- Si no esperaba nada (el `NAK` vino por un `OK` o un `ERR`, que son terminales), no hace nada.
- **Después:** el contador `lost_tx` de la telemetría.

<span style="color:green">=============================================================</span>

## f_serial_stop_wait

Hoja `f_serial_stop_wait`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_serial_stop_wait
    G_COMM_WAITING = 0
    G_GETALL_INDEX = GETALL_OFF // corta un GETALL en curso
FIN f_serial_stop_wait
```

- La usan `f_serial_wait_for` (sin respuesta), `f_cmd_nak` (sin más reintentos) y `f_serial_process_cmd` (la PC contestó algo que no es `OK` ni `NAK`).
- Con `OK` no se usa: el `OK` solo baja `G_COMM_WAITING`, porque puede seguir el `GETALL`.

<span style="color:green">=============================================================</span>

## f_cmd_ok

Hoja `f_cmd_ok`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_cmd_ok (data, length)
    si G_GETALL_INDEX != GETALL_OFF // hay un GETALL en curso: el OK es por el PAR anterior
        G_GETALL_INDEX++
        si G_GETALL_INDEX < PARAM_COUNT
            n = f_param_format (G_GETALL_INDEX, text)
            f_serial_send (CMD_PAR, text, n)
        si no
            G_GETALL_INDEX = GETALL_OFF // terminaron todos
    devolver RES_NONE // terminal
FIN f_cmd_ok
```

<span style="color:green">=============================================================</span>

## f_cmd_set

Hoja `f_cmd_set`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

`SET nombre,valor`. Nunca se aplica a medias: todo se controla antes de tocar nada.

```
INICIO f_cmd_set (data, length)
    si no hay coma -> devolver RES_ERR_SYNTAX
    index = f_param_find (data, letras antes de la coma)
    si index == PARAM_NONE -> devolver RES_ERR_NAME
    si f_param_parse (texto después de la coma, decimals de la fila, &value) != RES_OK
        devolver RES_ERR_SYNTAX
    si value < min o value > max -> devolver RES_ERR_RANGE // se rechaza, no se recorta
    si PF_CHOICE y value no es min ni max -> devolver RES_ERR_RANGE // START_SPD: 33 o 45
    // EN ESPERA: PF_STOP con el PWM andando -> RES_ERR_STATE (entra con G_STATE)
    f_eeprom_set (index, value)
    si index == P_MAGNETS -> f_control_calibrate // la huella vieja no vale (etapa B)
    si index == P_DUTY33 o index == P_DUTY45 -> G_CTRL_FF [index - P_DUTY33] = 0 // vuelve el duty de la EEPROM (etapa B)
    si ((index == P_DUTY33 o index == P_RPM33) y G_SPEED_NOW == 33) o ((index == P_DUTY45 o index == P_RPM45) y G_SPEED_NOW == 45)
        f_control_apply // duty de partida y vuelta objetivo nuevos en el acto (agregado 2026-10-20, RPM en la etapa B)
    devolver RES_OK
FIN f_cmd_set
```

<span style="color:green">=============================================================</span>

## f_cmd_getone

Hoja `f_cmd_getone`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_cmd_getone (data, length)
    index = f_param_find (data, length)
    si index == PARAM_NONE -> devolver RES_ERR_NAME
    n = f_param_format (index, text) // text: local, 24 bytes
    f_serial_send (CMD_PAR, text, n) // no terminal: espera el OK
    devolver RES_NONE // ya respondió
FIN f_cmd_getone
```

<span style="color:green">=============================================================</span>

## f_cmd_getall

Hoja `f_cmd_getall`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_cmd_getall (data, length)
    G_GETALL_INDEX = 0
    n = f_param_format (0, text)
    f_serial_send (CMD_PAR, text, n) // cada OK de la PC dispara el siguiente (f_cmd_ok)
    devolver RES_NONE
FIN f_cmd_getall
```

<span style="color:green">=============================================================</span>

## f_cmd_defaults

Hoja `f_cmd_defaults`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_cmd_defaults (data, length)
    f_eeprom_defaults
    devolver RES_OK
FIN f_cmd_defaults
```

<span style="color:green">=============================================================</span>

## f_cmd_cal (data, length)

Hoja `f_cmd_cal`. Archivo `serial.c`. Estado: **nueva (2026-10-20, etapa B), probada.**

`CAL` (0x10): calibrar de nuevo la huella de los imanes, por ejemplo si se movió un imán. Se acepta en `ST_STARTUP`, `ST_RUN` y `ST_STOP`.

```
INICIO f_cmd_cal (data, length)
    f_control_calibrate
    devolver RES_OK
FIN f_cmd_cal
```

- La calibración corre sola en `ST_RUN`; el `TLM` (campo 9) muestra en qué está. En el monitor se manda con Ctrl+E: `CAL`.

<span style="color:green">=============================================================</span>

## f_cmd_run / f_cmd_stop / f_cmd_speed (data, length)

Hojas `f_cmd_run`, `f_cmd_stop`, `f_cmd_speed`. Archivo `serial.c`. Estado: **aprobado, probado (2026-10-08).** Eran esqueleto. `f_cmd_speed` modificada (2026-10-21): el interruptor manda, probada.

```
INICIO f_cmd_run
    f_control_start, devolver RES_OK // solo en ST_STOP (lo filtra la máscara)
FIN f_cmd_run

INICIO f_cmd_stop
    f_control_standby, devolver RES_OK // en ST_STARTUP y ST_RUN
FIN f_cmd_stop

INICIO f_cmd_speed
    si DATOS no es 33 ni 45 -> devolver RES_ERR_SYNTAX
    si valor != M_SW_RPM_SPEED -> devolver RES_ERR_STATE // el interruptor manda (2026-10-21)
    devolver RES_OK // ya es la del interruptor: f_control_switch la sostiene
FIN f_cmd_speed
```

<span style="color:green">=============================================================</span>

## f_control_start

Hoja `f_control_start`. Archivo `control.c`. Estado: **modificada (2026-10-20, etapa B), probada.**

ARRANCAR: el motor en `G_SPEED_NOW`. La llaman `main` al terminar la inicialización y `f_cmd_run` (solo en `ST_STOP`).

```
INICIO f_control_start
    si G_STATE == ST_FAULT -> volver // en falla no arranca (agregado 2026-10-19)
    G_HALL_PULSES = 0 // la vuelta de antes de parar no vale: se mide de nuevo (etapa B)
    G_HALL_LAST_MS = f_get_ms () // la falla P cuenta desde el arranque (fallas)
    si G_FP_STATE == FP_CAL
        G_CAL_N = 0 // la calibración empieza de nuevo
    si no, si f_eeprom_fp_load (G_FP, magnets) // huella válida
        f_control_identify // identificar cada imán (fallas: era en línea)
    si no
        f_control_calibrate // sin huella válida: calibrar
    f_control_apply // duty de partida, vuelta objetivo y LED de G_SPEED_NOW
    f_pwm_start // (agregado)
    G_STATE = ST_STARTUP
FIN f_control_start
```

- **`G_HALL_PULSES = 0` (etapa B):** después de un `STOP`, si no, la primera vuelta saldría contra las marcas de antes de parar (varios segundos) y el PI la tomaría como real.
- **Huella (etapa B):** en cada arranque se carga de la EEPROM y se vuelven a identificar los imanes.
- **En espera:** la rampa.

<span style="color:green">=============================================================</span>

## f_control_standby

Hoja `f_control_standby`. Archivo `control.c`. Estado: **modificada (2026-10-17)**, probada.

STANDBY. La llama `f_cmd_stop` (en `ST_STARTUP` y `ST_RUN`).

```
INICIO f_control_standby
    f_control_learn // el duty con que venía, para el próximo arranque (etapa B)
    f_pwm_stop // (agregado)
    G_STATE = ST_STOP
FIN f_control_standby
```

<span style="color:green">=============================================================</span>

## f_control_speed

Hoja `f_control_speed`. Archivo `control.c`. Estado: **modificada (2026-10-20): duty aprendido y `START_SPD` en EEPROM**, probada.

CAMBIAR VELOCIDAD: pasa a la otra. La llama `f_control_switch` cuando el interruptor no coincide con la velocidad actual.

```
INICIO f_control_speed
    f_control_learn // el duty de la que deja, para cuando vuelva (etapa B)
    si G_SPEED_NOW == 33 -> G_SPEED_NOW = 45
    si no -> G_SPEED_NOW = 33
    f_control_apply // duty de partida, vuelta objetivo y LED de G_SPEED_NOW
FIN f_control_speed
```

- **`START_SPD` ya no se graba (2026-10-21):** con el interruptor, al encender manda su posición.

<span style="color:green">=============================================================</span>

## f_control_apply

Hoja `f_control_apply`. Archivo `control.c`. Estado: **modificada (2026-10-20, etapa B), probada.**

Carga el duty de partida, la vuelta objetivo del PI y el LED de `G_SPEED_NOW`.

```
INICIO f_control_apply
    idx = M_SPEED_INDEX (G_SPEED_NOW)
    si G_SPEED_NOW == 33 -> rpm = G_PARAMS [P_RPM33]
    si no -> rpm = G_PARAMS [P_RPM45]
    si G_CTRL_FF [idx] == 0
        G_CTRL_FF [idx] = G_PARAMS [P_DUTY33 + idx] << 16 // sin aprender: el de la EEPROM
    G_CTRL_TARGET = M_RPM_TO_PERIOD (rpm) // vuelta objetivo, µs
    G_CTRL_INTEGRAL = G_CTRL_FF [idx] // el PI arranca del duty de partida
    G_CTRL_STARTUP_N = 0
    f_pwm_set_duty (G_CTRL_INTEGRAL >> 8)
    si G_STATE == ST_RUN -> G_STATE = ST_STARTUP // espera entrar en la ventana
    M_LED_RPM (G_SPEED_NOW)
FIN f_control_apply
```

- **Duty de partida (feedforward):** el aprendido de esa velocidad (`G_CTRL_FF`, lo guarda `f_control_learn` al parar o cambiar de velocidad); si no hay, `DUTY33` / `DUTY45` de la EEPROM. El PI solo corrige.
- **Vuelve a `ST_STARTUP`** si estaba en `ST_RUN`: con la velocidad nueva, la vuelta medida (promedio de una vuelta) tarda en llegar; el PI recién entra en la ventana. En `ST_STOP` y `ST_FAULT` no toca el estado.
- **La llaman** `f_control_start`, `f_control_speed` y `f_cmd_set` (DUTY o RPM de la velocidad actual).

<span style="color:green">=============================================================</span>

## f_control_switch

Hoja `f_control_switch`. Archivo `control.c`. Estado: **modificada (2026-10-21): interruptor en vez de pulsador**, probada en la bandeja.

Interruptor 33/45 (SW_RPM): cerrado = 33, abierto = 45. La llama `main` en cada vuelta del lazo.

```
INICIO f_control_switch
    speed = M_SW_RPM_SPEED // cerrado = 33, abierto = 45
    si speed != G_SPEED_NOW -> f_control_speed
FIN f_control_switch
```

- **El interruptor manda siempre:** si su posición no coincide con la velocidad actual, cambia. Al encender, `main` arranca en la que marca.
- **Mismo circuito:** el antirrebote es por hardware (RC); se lee directo.
- **Era `f_control_button`** (pulsador, por flanco con `G_SW_RPM_PREV`).

<span style="color:green">=============================================================</span>

## f_control_heartbeat

Hoja `f_control_heartbeat`. Archivo `control.c`. Estado: **nueva (2026-10-19)**, probada.

Latido al watchdog analógico (bomba de carga). La llama `main` al principio de cada vuelta del lazo.

```
INICIO f_control_heartbeat
    now = f_get_ms ()
    si now != G_PULSE_MS
        G_PULSE_MS = now
        M_PULSE_TOGGLE // conmuta PULSE: cuadrada de 500 Hz
FIN f_control_heartbeat
```

- **En el lazo, no en una ISR:** si el lazo se cuelga, el latido para, OK_WD cae y el relé abre aunque el tick siga andando.

<span style="color:green">=============================================================</span>

## f_rele_onoff (mode, origin)

Hoja `f_rele_onoff`. Archivo `control.c`. Estado: **modificada (2026-10-19)**, probada.

Único lugar donde se activa o desactiva la autorización del relé (RELAY).

```
INICIO f_rele_onoff (mode, origin)
    si mode == RELAY_ON y G_STATE != ST_FAULT -> M_RELAY_ALLOW // (modificado: en falla nunca autoriza)
    si no -> M_RELAY_DENY
FIN f_rele_onoff
```

- **`origin`:** quién pide: `ORIGIN_BOOT` (fin de la inicialización) u `ORIGIN_FAULT` (`f_control_fault`).
- **Regla:** en falla nunca autoriza; solo se sale apagando el equipo.
- **En espera:** las demás fallas del checklist.

<span style="color:green">=============================================================</span>

## f_control_fuse

Hoja `f_control_fuse`. Archivo `control.c`. Estado: **nueva (2026-10-19)**, probada.

Lee FUSE (PB2): alto = fusible sano. La llama `main` antes de arrancar el motor y en cada vuelta del lazo.

```
INICIO f_control_fuse
    si no M_FUSE_OK y G_STATE != ST_FAULT -> f_control_fault (FAULT_1_FUSE)
FIN f_control_fuse
```

- Entra en falla una sola vez: después ya está en `ST_FAULT`.
- FUSE viene filtrado por hardware (R24/R29/C1): se lee directo.

<span style="color:green">=============================================================</span>

## f_control_overcurrent

Hoja `f_control_overcurrent`. Archivo `control.c`. Estado: **nueva (2026-10-20), probada:** con una resistencia entre +motor y drain corta el relé en el acto y da 2 parpadeos.

Lee OVRC (PD2): alto = sobrecorriente. La llama `main` antes de arrancar el motor y en cada vuelta del lazo, al lado de `f_control_fuse`.

```
INICIO f_control_overcurrent
    si M_OVRC_FAULT y G_STATE != ST_FAULT -> f_control_fault (FAULT_2_OVERCURRENT)
FIN f_control_overcurrent
```

- **El corte lo hace el hardware:** el LM393 enclavado abre el relé por OK_OVRC. El micro se entera, corta el PWM y queda en falla 2 (2 parpadeos).
- **Por lectura, sin interrupción:** OVRC queda enclavada hasta apagar; no se pierde.
- **OVRC** entrada sin pull-up (`M_CONFIG_PORTS`): la maneja el LM393.

<span style="color:green">=============================================================</span>

## f_control_fault (code)

Hoja `f_control_fault`. Archivo `control.c`. Estado: **nueva (2026-10-19)**, probada.

ENTRAR EN FALLA.

```
INICIO f_control_fault (code)
    f_pwm_stop
    f_rele_onoff (RELAY_OFF, ORIGIN_FAULT)
    G_STATE = ST_FAULT
    G_FAULT_CODE = code
    G_FAULT_FLT_NEW = 1 // FLT por el serie
FIN f_control_fault
```

- **No se sale sola:** ninguna función pasa de `ST_FAULT` a otro estado; solo apagando el equipo.
- **LERR:** los parpadeos por código los hace `f_control_led` (fallas: era fijo).

<span style="color:green">=============================================================</span>

## f_pwm_init

Hoja `f_pwm_init`. Archivo `pwm.c`. Estado: **nueva (2026-10-17)**, probada.

```
INICIO f_pwm_init
    M_CONFIG_TIMER_0 // fast PWM 8 bits, duty 0, salida desconectada
    M_ENABLE_TIMER_0 // sin prescaler: 62,5 kHz
    M_ENABLE_PWM_INT // ISR_pwm: reparte la fracción del duty (etapa B)
FIN f_pwm_init
```

- PWMO (PD6) queda en bajo hasta `f_pwm_start`.
- **`ISR_pwm` (etapa B):** carga OCR0A en cada ciclo; anda siempre, también con la salida desconectada.

<span style="color:green">=============================================================</span>

## f_pwm_set_duty (duty)

Hoja `f_pwm_set_duty`. Archivo `pwm.c`. Estado: **nueva (2026-10-17)**, probada.

**Modificada (2026-10-20, etapa B):** el duty es de 16 bits en 8.8.

```
INICIO f_pwm_set_duty (duty)
    G_PWM_DUTY = duty // para el TLM
    ATOMIC_BLOCK // ISR_pwm lee los dos juntos
        G_PWM_INT_ISR = duty >> 8
        G_PWM_FRAC_ISR = duty & 0xFF
FIN f_pwm_set_duty
```

- **De 0 a `PWM_DUTY_MAX` (0xFF00).** No valida: el que llama garantiza el rango (`f_control_apply` con `DUTY` ≤ 255, `f_control_update` recortado).
- **OCR0A ya no se carga acá:** lo carga `ISR_pwm` en cada ciclo.

<span style="color:green">=============================================================</span>

## f_pwm_start

Hoja `f_pwm_start`. Archivo `pwm.c`. Estado: **nueva (2026-10-17)**, probada.

```
INICIO f_pwm_start
    M_ENABLE_PWM_OUT // conecta OC0A al pin: el motor recibe el duty cargado
FIN f_pwm_start
```

<span style="color:green">=============================================================</span>

## f_pwm_stop

Hoja `f_pwm_stop`. Archivo `pwm.c`. Estado: **nueva (2026-10-17)**, probada.

```
INICIO f_pwm_stop
    M_DISABLE_PWM_OUT // desconecta OC0A, PWMO en bajo
FIN f_pwm_stop
```

<span style="color:green">=============================================================</span>

## ISR_hall

Hoja `ISR_hall`. Archivo `isrs.c`. Estado: **aprobada (2026-10-20), traída de INVERTER_12_220**, probada.

Flanco de subida en HALL (PD3, INT1): pasó un imán (el sensor da un pulso alto por imán). Arma la marca de tiempo con resolución de 4 µs.

```
INICIO ISR_hall
    count = M_TIMER2_COUNT // TCNT2
    ms = G_MS_TICKS_ISR
    si M_TIMER2_PENDING y count < TICKS_PER_MS / 2 // el tick pasó pero ISR_tick todavía no corrió
        ms++
    G_HALL_STAMP_ISR = ms x TICKS_PER_MS + count // unidades de 4 µs
    G_HALL_NEW_ISR = 1
FIN ISR_hall
```

- **La trampa del Timer2:** si el Timer2 acaba de pasar de 249 a 0 y `ISR_tick` no corrió, el contador de ms está atrasado; se ve por el flag OCF2A levantado.

<span style="color:green">=============================================================</span>

## ISR_pwm

Hoja `ISR_pwm`. Archivo `isrs.c`. Estado: **aprobada (2026-10-20, etapa B)**, probada.

Desborde del Timer0 (`TIMER0_OVF_vect`): una vez por ciclo del PWM, 62,5 kHz. Reparte la fracción del duty (dithering).

```
INICIO ISR_pwm
    acc = G_PWM_ACC_ISR + G_PWM_FRAC_ISR // uint8: da la vuelta
    si acc < G_PWM_FRAC_ISR // se pasó de 255
        M_PWM_DUTY (G_PWM_INT_ISR + 1) // el escalón de arriba
    si no
        M_PWM_DUTY (G_PWM_INT_ISR)
    G_PWM_ACC_ISR = acc
FIN ISR_pwm
```

- **Promedio:** en 256 ciclos salen FRAC ciclos con INT + 1: INT + FRAC / 256. La componente más baja del reparto está en 62,5 kHz / 256 = 244 Hz; el plato no la ve.
- **OCR0A tiene doble buffer:** lo que se carga acá sale en el ciclo siguiente.
- **INT + 1 nunca pasa de 255:** con INT = 255 la fracción es 0 (`PWM_DUTY_MAX`).
- **CPU:** ~52 ciclos por entrada contados en el desensamblado, de 256: ~20 %. La ISR del hall (INT1) tiene más prioridad que el desborde del Timer0: su marca no se atrasa más que lo que dura esta ISR.

<span style="color:green">=============================================================</span>

## f_control_period

Hoja `f_control_period`. Archivo `control.c`. Estado: **aprobada (2026-10-20), probada.**

Mide la vuelta del plato con los 8 imanes. La llama `main` en cada vuelta del lazo.

```
INICIO f_control_period
    si no G_HALL_NEW_ISR -> volver
    ATOMIC_BLOCK
        stamp = G_HALL_STAMP_ISR
        G_HALL_NEW_ISR = 0
    magnets = G_PARAMS [P_MAGNETS]
    G_HALL_SEGMENT = (stamp - G_HALL_PREV_STAMP) x 4 // µs desde el imán anterior
    G_HALL_PREV_STAMP = stamp
    G_HALL_LAST_MS = f_get_ms () // para la falla P (fallas)
    si G_HALL_PULSES >= magnets // ya hay una vuelta registrada
        G_HALL_PERIOD = (stamp - G_HALL_RING [G_HALL_INDEX]) x 4 // vuelta completa, µs
        G_HALL_MAGNET = G_HALL_INDEX
        G_HALL_PERIOD_NEW = 1 // para el TLM
        f_control_measure (magnets) // huella y vuelta para el PI (etapa B)
        G_CTRL_NEW = 1 // para f_control_update (etapa B)
        G_FAULT_PERIOD_NEW = 1 // para la sobrevelocidad (fallas)
    si no
        G_HALL_PULSES++ // todavía no hay una vuelta
    G_HALL_RING [G_HALL_INDEX] = stamp
    G_HALL_INDEX++ ; si llega a magnets vuelve a 0
FIN f_control_period
```

- **Vuelta completa:** cada imán contra sí mismo una vuelta antes: el espaciado irregular se cancela solo. Una medición por pulso, 8 por vuelta.
- **Tramo:** tiempo desde el imán anterior. Tramo / vuelta es la fracción de vuelta de cada imán: la huella del espaciado. El primer tramo después del arranque es basura, pero no sale: el TLM lo manda solo con una vuelta completa.
- **Restas sin signo:** aguantan la vuelta del contador de 4 µs (~4,8 h).
- **Esqueleto:** sin ventana de período válido ni pulsos perdidos; primero se ven los pulsos reales en el monitor. El antirrebote, si hace falta, por hardware.
- **`G_CTRL_NEW` (etapa B):** bandera aparte de la del TLM; cada una la baja su lector.

<span style="color:green">=============================================================</span>

## f_control_update

Hoja `f_control_update`. Archivo `control.c`. Estado: **aprobada (2026-10-20, etapa B), probada.**

El lazo de velocidad: un PI (proporcional-integral), una corrección por imán. La llama `main` en cada vuelta del lazo, después de `f_control_period`.

```
INICIO f_control_update
    si no G_CTRL_NEW -> volver
    G_CTRL_NEW = 0
    magnets = G_PARAMS [P_MAGNETS]
    error = G_CTRL_MEASURE - G_CTRL_TARGET // µs; + = lento
    si G_STATE == ST_STARTUP
        G_CTRL_STARTUP_N++ // hasta 255
        si |error| >= G_CTRL_TARGET >> CTRL_LOCK_SHIFT y G_CTRL_STARTUP_N < CTRL_STARTUP_REVS x magnets
            volver // todavía lejos: sigue el duty de partida
        G_STATE = ST_RUN // en la ventana o se cumplió el plazo
    si no, si G_STATE != ST_RUN -> volver // ST_STOP o ST_FAULT
    si G_FP_STATE == FP_CAL y G_CAL_N >= CAL_SETTLE_REVS x magnets -> volver // calibrando: duty fijo
    kp = G_PARAMS [P_KP] ; ki = G_PARAMS [P_KI]
    si G_FP_STATE != FP_LOCKED // sin identificar: la vuelta entera, más lenta
        kp = kp >> CTRL_REV_SHIFT ; ki = ki >> CTRL_REV_SHIFT
    error = M_CLAMP (error, -CTRL_ERROR_MAX, CTRL_ERROR_MAX)
    G_CTRL_INTEGRAL += (error x ki) >> CTRL_SHIFT
    G_CTRL_INTEGRAL = M_CLAMP (G_CTRL_INTEGRAL, 0, PWM_DUTY_MAX << 8) // anti-windup
    out = G_CTRL_INTEGRAL + ((error x kp) >> CTRL_SHIFT)
    out = M_CLAMP (out, 0, PWM_DUTY_MAX << 8)
    f_pwm_set_duty (out >> 8) // 16.16 a 8.8
FIN f_control_update
```

- **Medición:** `G_CTRL_MEASURE`, de `f_control_measure`: imán a imán con los imanes identificados; si no, la vuelta entera y las ganancias / 4.
- **Plazo de `ST_STARTUP`:** si el duty de partida quedó lejos, el PI entra igual a las `CTRL_STARTUP_REVS` vueltas: no se traba.
- **Calibrando:** pasado el asentamiento el duty queda fijo, así el PI no se mete en la huella.
- **Unidades:** error en µs; integral y salida en 16.16 (1/65536 de cuenta de duty). Error recortado a 100000 µs × KP o KI de hasta 10000 = 1·10⁹: entra en int32.
- **KP 1200 / KI 150 (probado 2026-10-20):** variación rápida dentro de la vuelta 0,132 % contra 0,131 % a lazo abierto: **sin WOW propio**. 2000/300 agrega un poco (0,147 %), 3000/500 más (0,196 %), 4500/800 oscila. El límite es la mecánica (motor, correa, plato), no la medición.
- **Lo que no corrige:** el WOW de una vez por vuelta (la huella lo absorbe: desde los imanes no se separa geometría de velocidad) y el de la polea (~10 Hz). Es la etapa del WOW, con el tono del disco de prueba.
- **Fuera de la etapa:** fallas P/H/L, LED de enganche, hall errático.

<span style="color:green">=============================================================</span>

## f_control_learn

Hoja `f_control_learn`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, etapa B), probada.**

Guarda la integral como duty de partida de la velocidad actual. La llaman `f_control_standby` y `f_control_speed`.

```
INICIO f_control_learn
    si G_STATE == ST_RUN -> G_CTRL_FF [M_SPEED_INDEX (G_SPEED_NOW)] = G_CTRL_INTEGRAL
FIN f_control_learn
```

- **Solo en `ST_RUN`:** es el duty con que el PI la estaba sosteniendo. Vive en RAM; `SET DUTY33` / `DUTY45` lo borra y vuelve el de la EEPROM.

<span style="color:green">=============================================================</span>

## f_control_calibrate

Hoja `f_control_calibrate`. Archivo `control.c`. Estado: **nueva (2026-10-20, etapa B), probada.**

Pide calibrar la huella de los imanes. La llaman `f_control_start` (sin huella válida en la EEPROM), `f_cmd_cal` y `f_cmd_set` al cambiar `MAGNETS`.

```
INICIO f_control_calibrate
    G_FP_STATE = FP_CAL
    G_CAL_N = 0
    G_LOCK_N = 0 ; G_LOCK_BAD = 0 // (fallas)
FIN f_control_calibrate
```

<span style="color:green">=============================================================</span>

## f_control_identify

Hoja `f_control_identify`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, fallas), probada.**

Pide identificar los imanes contra la huella guardada. La llama `f_control_start` (huella válida) y `f_control_lock_sample` (la numeración se corrió).

```
INICIO f_control_identify
    G_FP_STATE = FP_ID
    G_ID_N = 0 ; G_ID_LAST = ID_NONE
    G_LOCK_N = 0 ; G_LOCK_BAD = 0
FIN f_control_identify
```

<span style="color:green">=============================================================</span>

## f_control_lock_sample (sample, p, magnets)

Hoja `f_control_lock_sample`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, fallas), probada.**

Hall errático: con los imanes identificados, guarda la vuelta y vigila que siga coincidiendo con la huella. La llama `f_control_measure` en `FP_LOCKED`.

```
INICIO f_control_lock_sample (sample, p, magnets)
    G_FP_SAMPLE [p] = sample // por imán físico
    G_LOCK_N++
    si G_LOCK_N < magnets -> volver
    si f_control_fp_error (0, magnets) >= LOCK_MAX x magnets -> G_LOCK_BAD++ // vuelta que no coincide
    si no -> G_LOCK_BAD = 0
    G_LOCK_N = 0
    si G_LOCK_BAD >= LOCK_BAD_REVS -> f_control_identify // la numeración se corrió
FIN f_control_lock_sample
```

- **Sin el corrimiento parejo** (`f_control_fp_error`): frenar o acelerar parejo no cuenta; un pulso perdido o de más desordena el dibujo.
- **No es falla:** mientras identifica, el PI mide la vuelta entera.
- **EN ESPERA:** con el cepillo apretado un enganchón desparejo todavía lo dispara (probado: identifica de nuevo ~3 vueltas después de soltar). Evaluar solo las vueltas tranquilas (dentro de la ventana) y resincronizar directo contra la rotación vecina que gane, sin pasar por `FP_ID`.

<span style="color:green">=============================================================</span>

## f_control_sustained (cond, on, t0, now, time)

Hoja `f_control_sustained`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, fallas), probada.**

Devuelve 1 si la condición se sostiene hace `time` ms. `on` y `t0` son los de la falla L. La llama `f_control_faults`.

```
INICIO f_control_sustained (cond, on, t0, now, time)
    si no cond
        *on = 0 // se cortó: la cuenta vuelve a cero
        devolver 0
    si no *on
        *on = 1 ; *t0 = now // empieza a contar
        devolver 0
    devolver now - *t0 >= time
FIN f_control_sustained
```

<span style="color:green">=============================================================</span>

## f_control_led

Hoja `f_control_led`. Archivo `control.c`. Estado: **nueva (2026-10-20), probada.**

LED de error (LERR) por parpadeos, sin bloquear el lazo. La llama `main` en cada vuelta del lazo, después de `f_control_faults`.

```
INICIO f_control_led
    now = f_get_ms ()
    si G_STATE == ST_FAULT -> mode = LED_FAULT
    si no, si G_FP_STATE == FP_CAL -> mode = LED_CAL
    si no -> mode = LED_OFF
    si mode != G_LED_MODE // cambio de dibujo: arranca de cero
        G_LED_MODE = mode ; G_LED_COUNT = 0 ; G_LED_T0 = now ; G_LED_WAIT = 0
        M_LERR_OFF
    si mode == LED_OFF -> volver
    si now - G_LED_T0 < G_LED_WAIT -> volver
    G_LED_T0 = now
    si mode == LED_CAL
        M_LERR_ON // calibrando: fijo prendido (2026-10-22)
        volver
    si G_LED_COUNT == 0 -> G_LED_COUNT = 2 x G_FAULT_CODE // empieza la serie
    G_LED_COUNT--
    si G_LED_COUNT es impar
        M_LERR_ON ; G_LED_WAIT = LED_ON_TIME
    si no
        M_LERR_OFF
        si G_LED_COUNT == 0 -> G_LED_WAIT = LED_PAUSE_TIME // fin de la serie
        si no -> G_LED_WAIT = LED_OFF_TIME
FIN f_control_led
```

| Parpadeos | Falla |
|---|---|
| 1 | `FAULT_1_FUSE`: fusible quemado |
| 2 | `FAULT_2_OVERCURRENT`: sobrecorriente (EN ESPERA: leer OVRC) |
| 3 | `FAULT_3_STOPPED`: plato quieto |
| 4 | `FAULT_4_OVERSPEED`: sobrevelocidad |
| 5 | `FAULT_5_UNDERSPEED`: subvelocidad sostenida |

- **Falla:** cada parpadeo 250 ms prendido / 250 ms apagado, 2,5 s apagado entre series; se repite hasta que se resetee el micro.
- **Calibrando la huella:** fijo prendido: no tocar el plato. Era 1 s / 1 s y se confundía con la falla 1 (2026-10-22).
- **El watchdog analógico no tiene código:** si dispara, el micro está colgado y no puede parpadear.

<span style="color:green">=============================================================</span>

## f_control_faults

Hoja `f_control_faults`. Archivo `control.c`. Estado: **nueva (2026-10-20), probada en el banco.**

Fallas del hall: P, H y L. La llama `main` en cada vuelta del lazo, después de `f_control_update`.

```
INICIO f_control_faults
    si G_STATE == ST_FAULT // en falla: se reafirma en cada vuelta, aunque ya estén apagados
        f_pwm_stop
        f_rele_onoff (RELAY_OFF, ORIGIN_FAULT)
        volver
    si G_STATE != ST_STARTUP y G_STATE != ST_RUN
        G_OVER_ALERT = 0 ; G_FAULT_PERIOD_NEW = 0 ; G_UNDER_ON = 0
        volver
    now = f_get_ms ()
    si now - G_HALL_LAST_MS >= FAULT_P_TIME -> f_control_fault (FAULT_3_STOPPED), volver // P: plato quieto
    si G_FAULT_PERIOD_NEW
        G_FAULT_PERIOD_NEW = 0
        si f_control_overspeed () -> f_control_fault (FAULT_4_OVERSPEED), volver // H: por encima de la máxima
    si G_STATE != ST_RUN // en ST_STARTUP L no vale
        G_UNDER_ON = 0
        volver
    si f_control_sustained (G_HALL_PERIOD x (100 - FAULT_SPEED_PCT) > G_CTRL_TARGET x 100, &G_UNDER_ON, &G_UNDER_T0, now, FAULT_L_TIME)
        f_control_fault (FAULT_5_UNDERSPEED) // L: más de 15 % lento 20 s
FIN f_control_faults
```

- **P (3), probada:** frenando el plato hasta pararlo salta a los 3 s.
- **H (4), probada:** puenteando drain–source del IRFZ44N (MOSFET en corto): alerta a 52 RPM, falla una vuelta después a 74 RPM (~0,8 s), y el relé cortó el motor con el puente puesto.
- **L (5), probada:** frenando a medias más de 20 s. El cepillado normal (probado hasta −55 % durante 16 s) no la dispara.
- **Vuelta entera** (`G_HALL_PERIOD`) y no la imán a imán: es la robusta, no depende de la huella.
- **`f_control_fault`** no se sale sola: solo apagando el equipo. LERR, relé abierto y `FLT` por el serie.

<span style="color:green">=============================================================</span>

## f_control_overspeed

Hoja `f_control_overspeed`. Archivo `control.c` (static). Estado: **nueva (2026-10-20), probada.**

Sobrevelocidad, con cada vuelta nueva. Devuelve 1 si es falla. La llama `f_control_faults`.

```
INICIO f_control_overspeed
    si no G_OVER_ALERT
        si G_HALL_PERIOD <= M_RPM_TO_PERIOD (OVER_ALERT_RPM)
            G_OVER_ALERT = 1 ; G_OVER_N = 0 // pasó de 48: alerta
        devolver 0
    G_OVER_N++
    si G_OVER_N < magnets -> devolver 0 // todavía no hay una vuelta completa nueva
    G_OVER_N = 0
    si G_HALL_PERIOD <= M_RPM_TO_PERIOD (OVER_FAULT_RPM) -> devolver 1 // pasó de 49: falla
    si G_HALL_PERIOD > M_RPM_TO_PERIOD (OVER_ALERT_RPM) -> G_OVER_ALERT = 0 // se estabilizó
    devolver 0 // entre 48 y 49: sigue la alerta
FIN f_control_overspeed
```

- **Umbrales fijos** por encima de la máxima (45), sin importar la velocidad elegida: que 33 suba no es drama; si es una falla real, tarde o temprano pasa de 45.
- **Causa probable:** MOSFET en corto o el driver que lo deja prendido (el monitor la muestra así).
- **`RPM45`** acepta hasta 48.000: con ese valor la alerta queda prendida, pero nunca llega a falla.

<span style="color:green">=============================================================</span>

## f_control_measure (magnets)

Hoja `f_control_measure`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, etapa B), probada.**

Vuelta para el PI. La llama `f_control_period` con cada vuelta nueva.

```
INICIO f_control_measure (magnets)
    a = G_HALL_MAGNET // imán por orden de llegada
    dev = G_HALL_SEGMENT x magnets - G_HALL_PERIOD // µs de vuelta
    dev = M_CLAMP (dev, -FP_DEV_MAX, FP_DEV_MAX)
    sample = (dev << 15) / G_HALL_PERIOD // Q15
    sample = M_CLAMP (sample, -FP_MAX, FP_MAX)
    si G_FP_STATE == FP_LOCKED
        p = a + G_FP_OFFSET // imán físico
        si p >= magnets -> p = p - magnets
        G_CTRL_MEASURE = G_HALL_SEGMENT x magnets - (G_FP [p] x G_HALL_PERIOD) >> 15 // 64 bits
        f_control_lock_sample (sample, p, magnets) // hall errático (fallas)
        volver
    si G_FP_STATE == FP_CAL -> f_control_cal_sample (sample, a, magnets)
    si no, si G_FP_STATE == FP_ID -> f_control_id_sample (sample, a, magnets)
    G_CTRL_MEASURE = G_HALL_PERIOD // sin identificar: la vuelta entera
FIN f_control_measure
```

- **Huella:** desvío de MAGNETS × tramo respecto de la vuelta, en Q15, de cada imán físico. Es geométrica: una sola para 33 y 45 (en 45 queda un residuo de una vez por vuelta de ±0,09 %: WOW real que cambia con la velocidad).
- **64 bits** en la corrección: con el plato lento la vuelta es larga.
- **Numeración:** si se pierde o sobra un pulso, se corre. **En espera:** hall errático.

<span style="color:green">=============================================================</span>

## f_control_cal_sample (sample, a, magnets)

Hoja `f_control_cal_sample`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, etapa B), probada.**

Calibración de la huella, una muestra por imán. La llama `f_control_measure` en `FP_CAL`.

```
INICIO f_control_cal_sample (sample, a, magnets)
    si G_STATE != ST_RUN o |G_HALL_PERIOD - G_CTRL_TARGET| >= G_CTRL_TARGET >> CTRL_LOCK_SHIFT
        G_CAL_N = 0 // fuera de la ventana: de nuevo
        volver
    settle = CAL_SETTLE_REVS x magnets
    total = settle + CAL_REVS x magnets
    G_CAL_N++
    si G_CAL_N <= settle
        si G_CAL_N == settle -> G_CAL_SUM [0..1][] = 0 // empieza a sumar limpio
        volver
    si G_CAL_N <= settle + CAL_REVS / 2 x magnets -> G_CAL_SUM [0][a] += sample // primera mitad
    si no -> G_CAL_SUM [1][a] += sample // segunda mitad
    si G_CAL_N < total -> volver
    ok = 1
    para cada imán i
        ha = G_CAL_SUM [0][i] / (CAL_REVS / 2) ; hb = G_CAL_SUM [1][i] / (CAL_REVS / 2)
        si |ha - hb| > CAL_TOL -> ok = 0 // las mitades no coinciden
        G_FP [i] = (ha + hb) / 2
    para cada rotación k = 1 .. magnets - 1
        e = suma de |G_FP [i] - G_FP [(i + k) mod magnets]|
        si e < CAL_UNIQUE x magnets -> ok = 0 // una rotación se parece: no se podría identificar
    si ok
        f_eeprom_fp_save (G_FP, magnets)
        G_FP_OFFSET = 0 // el físico es el de llegada
        G_FP_STATE = FP_LOCKED
    G_CAL_N = 0 // listo, o de nuevo
FIN f_control_cal_sample
```

- **Duty fijo** desde el fin del asentamiento (lo corta `f_control_update`): el PI no se mete en la huella.
- **Tolerancia entre mitades ~0,1 %:** con ~0,08 % de ruido por muestra, 16 vueltas por mitad no dan para pedir menos sin rechazar calibraciones buenas.
- **Probada:** ~67 s en 33; después, la media imán a imán da ±0,04 %.

<span style="color:green">=============================================================</span>

## f_control_fp_error (k, magnets)

Hoja `f_control_fp_error`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, fallas), probada.**

Desvío de la vuelta guardada en `G_FP_SAMPLE` contra la huella rotada `k` (muestra `i` contra el imán físico `i + k`). La usan `f_control_id_sample` (`k` = 0 .. magnets − 1) y `f_control_lock_sample` (`k` = 0).

```
INICIO f_control_fp_error (k, magnets)
    mean = suma de G_FP_SAMPLE [0 .. magnets - 1] / magnets
    e = 0 ; p = k
    para i = 0 .. magnets - 1
        e += |G_FP_SAMPLE [i] - mean - G_FP [p]|
        p++ ; si llega a magnets vuelve a 0
    devolver e
FIN f_control_fp_error
```

- **Sin el corrimiento parejo:** la media de la vuelta se resta. Acelerar o frenar, cepillo incluido, corre todas las muestras igual y no cuenta; un pulso perdido o de más desordena el dibujo y sí cuenta.
- **Por qué:** el hall mide tiempo y la huella es ángulo; la relación de ticks es la huella solo con la velocidad constante dentro de la vuelta.

<span style="color:green">=============================================================</span>

## f_control_id_sample (sample, a, magnets)

Hoja `f_control_id_sample`. Archivo `control.c` (static). Estado: **nueva (2026-10-20, etapa B), modificada (fallas), probada.**

Identificación de los imanes: guarda la vuelta y la compara contra las MAGNETS rotaciones de la huella guardada. La llama `f_control_measure` en `FP_ID`.

```
INICIO f_control_id_sample (sample, a, magnets)
    G_FP_SAMPLE [a] = sample // por orden de llegada
    G_ID_N++
    si G_ID_N < magnets -> volver
    para k = 0 .. magnets - 1 // rotación k: imán físico = llegada + k
        e = f_control_fp_error (k, magnets)
    best = la de menor e ; e1 = la menor ; e2 = la segunda
    si e1 < ID_MAX x magnets y e2 >= 2 x e1
        si best == G_ID_LAST // dos vueltas iguales
            G_FP_OFFSET = best
            G_FP_STATE = FP_LOCKED
        G_ID_LAST = best
    si no
        G_ID_LAST = ID_NONE
    G_ID_N = 0
FIN f_control_id_sample
```

- **Probada:** identifica ~3 vueltas después de la primera válida; con el cepillo apoyado no pasa (la velocidad cambia desparejo dentro de la vuelta) y lo logra ~3 vueltas después de soltarlo.

<span style="color:green">=============================================================</span>

## ISR_tick

Hoja `ISR_tick`. Archivo `isrs.c`. Estado: **aprobado, probado (500 Hz en PB1, 2026-10-07).**

Se dispara cada 1 ms. Timer2 en CTC con prescaler 64 y OCR2A = 249 (`M_CONFIG_TIMER_2`, `M_ENABLE_TIMER_2`, ya en `macros.h`).

```
INICIO ISR_tick
    G_MS_TICKS_ISR++
FIN ISR_tick
```

- **Contador libre:** nadie lo pone a cero. Todo se mide por diferencia sin signo; la vuelta (49 días) no molesta.
- **Por qué 32 bits y no 16:** con 16 el timestamp del Hall (`ms x 250 + TCNT2`) daría la vuelta en 16.384.000, que no es potencia de 2: la resta sin signo fallaría cada 65,5 s y el lazo metería un golpe. Con 32 da la vuelta en 2³² y la resta siempre da bien.
- **Prueba (esqueleto):** `COD_TEST/test_tick.c` lee solo el byte bajo de `G_MS_TICKS_ISR` (un byte se lee de una vez, no necesita `f_get_ms`) e invierte PB1 cada vez que cambia → cuadrada de 500 Hz.

<span style="color:green">=============================================================</span>

## f_get_ms

Hoja `f_get_ms`. Archivo `functions.c`. Estado: **aprobado, probado (2026-10-07).** La usan `f_serial_send`, `f_serial_wait_for`, `f_serial_heartbeat` y `f_cmd_nak`.

Única forma de leer `G_MS_TICKS_ISR` desde el lazo.

```
INICIO f_get_ms
    ATOMIC_BLOCK
        ms = G_MS_TICKS_ISR
    devolver ms
FIN f_get_ms
```

- **Por qué `ATOMIC_BLOCK`:** el uint32 se lee de a un byte; si `ISR_tick` entra en el medio, sale mitad viejo y mitad nuevo.
- **Uso:** `si f_get_ms() - t0 >= espera`.

<span style="color:green">=============================================================</span>

## f_format_fixed (value, decimals, text)

Hoja `f_format_fixed`. Archivo `functions.c`. Estado: **aprobado, probado (2026-10-07).** Factorizada de `f_param_format`.

Escribe un entero con signo como decimal: `(33333, 3)` → `33.333`, `(-500, 2)` → `-5.00`, `(-150, 0)` → `-150`.

```
INICIO f_format_fixed (value, decimals, text)
    n = 0
    si value < 0 -> text [n++] = '-', mag = -value ; si no mag = value
    scale = 10^decimals
    parte entera = mag / scale (ultoa)
    si decimals > 0 -> '.' + mag % scale con ceros a la izquierda (decimals cifras)
    devolver n // largo, sin el 0 final
FIN f_format_fixed
```

- La usan `f_param_format` (`PAR`) y `f_serial_telemetry` (campos 6, 7 y 8).

<span style="color:green">=============================================================</span>

## f_eeprom_load

Hoja `f_eeprom_load`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07).**

La llama `main` al arrancar, **siempre** (con o sin jumper).

```
INICIO f_eeprom_load
    leer de la EEPROM: count (byte 0), valores a G_PARAMS, crc
    si count != PARAM_COUNT o crc != CRC16 de count + G_PARAMS
        f_eeprom_defaults // vacía, corrupta o tabla cambiada
        G_EEPROM_BAD = 1 // para el display (E) y la telemetría
FIN f_eeprom_load
```

- **EEPROM:** `[count (1 byte)] [valores, 4 bytes c/u] [CRC16 (2 bytes)]` = 19 bytes con los 4 parámetros de ahora.

<span style="color:green">=============================================================</span>

## f_eeprom_defaults

Hoja `f_eeprom_defaults`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_eeprom_defaults
    para cada i: G_PARAMS [i] = default de PARAM_TABLE [i] (flash)
    f_eeprom_save
FIN f_eeprom_defaults
```

<span style="color:green">=============================================================</span>

## f_eeprom_set (index, value)

Hoja `f_eeprom_set`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07).**

No valida: el valor ya viene controlado por `f_cmd_set`.

```
INICIO f_eeprom_set (index, value)
    G_PARAMS [index] = value
    f_eeprom_save
FIN f_eeprom_set
```

<span style="color:green">=============================================================</span>

## f_eeprom_save

Hoja `f_eeprom_save`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_eeprom_save
    eeprom_update_byte (0, PARAM_COUNT)
    eeprom_update_block (G_PARAMS a partir del byte 1)
    eeprom_update_word (byte 1 + 4 x PARAM_COUNT, CRC16 de count + G_PARAMS)
FIN f_eeprom_save
```

- **`update`** (avr-libc) solo escribe los bytes que cambiaron. Cada byte tarda ~3,3 ms: un `SET` cambia hasta 6 bytes y frena el lazo ~20 ms. Las ISR siguen andando.

<span style="color:green">=============================================================</span>

## f_eeprom_fp_crc (fp, magnets)

Hoja `f_eeprom_fp_crc`. Archivo `eeprom.c` (static). Estado: **nueva (2026-10-20, etapa B), probada.**

```
INICIO f_eeprom_fp_crc (fp, magnets)
    crc = _crc16_update (0xFFFF, magnets)
    para cada byte de fp (2 x HALL_RING_SIZE): crc = _crc16_update (crc, byte)
    devolver crc
FIN f_eeprom_fp_crc
```

<span style="color:green">=============================================================</span>

## f_eeprom_fp_load (fp, magnets)

Hoja `f_eeprom_fp_load`. Archivo `eeprom.c`. Estado: **nueva (2026-10-20, etapa B), probada.**

Carga la huella de los imanes. La llama `f_control_start`.

```
INICIO f_eeprom_fp_load (fp, magnets)
    stored = eeprom_read_byte (EE_FP_MAGNETS)
    eeprom_read_block (fp, EE_FP, 2 x HALL_RING_SIZE)
    si stored != magnets o f_eeprom_fp_crc (fp, stored) != eeprom_read_word (EE_FP_CRC)
        devolver 0 // hay que calibrar
    devolver 1
FIN f_eeprom_fp_load
```

- **EEPROM:** después de los parámetros, `[magnets] [huella, 2 bytes × HALL_RING_SIZE] [CRC16]`. Si cambia `PARAM_COUNT` se corre la dirección y hay que calibrar de nuevo.

<span style="color:green">=============================================================</span>

## f_eeprom_fp_save (fp, magnets)

Hoja `f_eeprom_fp_save`. Archivo `eeprom.c`. Estado: **nueva (2026-10-20, etapa B), probada.**

Graba la huella de los imanes con su CRC. La llama `f_control_cal_sample` al aceptar la calibración.

```
INICIO f_eeprom_fp_save (fp, magnets)
    eeprom_update_byte (EE_FP_MAGNETS, magnets)
    eeprom_update_block (fp, EE_FP, 2 x HALL_RING_SIZE)
    eeprom_update_word (EE_FP_CRC, f_eeprom_fp_crc (fp, magnets))
FIN f_eeprom_fp_save
```

<span style="color:green">=============================================================</span>

## f_param_find (name, length)

Hoja `f_param_find`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07).**

```
INICIO f_param_find (name, length)
    para i de 0 a PARAM_COUNT - 1
        si name (length letras) == nombre de PARAM_TABLE [i] (flash, entero) -> devolver i
    devolver PARAM_NONE // 0xFF
FIN f_param_find
```

- Exige que el largo coincida: `RPM` no encuentra `RPM33`.

<span style="color:green">=============================================================</span>

## f_param_parse (text, length, decimals, value)

Hoja `f_param_parse`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07).**

Texto a entero en unidades de la resolución, **sin punto flotante**: con 3 decimales, `33.4` → 33400 y `33.3336` → 33334.

```
INICIO f_param_parse (text, length, decimals, value)
    si empieza con '-' -> negativo, se saltea
    parte entera: cifras hasta el '.' o el final; mag = mag x 10 + cifra
    después del '.': hasta decimals cifras más; si faltan, mag x 10 por cada una
    cifras de más: si la primera es >= 5, mag + 1 (redondea); el resto se ignora
    si hubo error de sintaxis // ninguna cifra, algo que no es cifra, más de 9 cifras
        devolver RES_ERR_SYNTAX
    value = mag con el signo
    devolver RES_OK
FIN f_param_parse
```

- **`RES_ERR_SYNTAX`** si: no hay ninguna cifra, aparece algo que no es cifra (salvo el `-` inicial y un `.`), o el número tiene más de 9 cifras (no entra en int32). Se va marcando mientras recorre el texto; la pregunta se hace al final.
- El rango lo controla quien llama.

<span style="color:green">=============================================================</span>

## f_param_format (index, text)

Hoja `f_param_format`. Archivo `eeprom.c`. Estado: **aprobado, probado (2026-10-07)**: usa `f_format_fixed` (GETONE da lo mismo que antes).

Arma `nombre,valor` para el `PAR`. Ej: `RPM33,33.333`, `TB_CORR,-150`, `AW_TH,3.00`.

```
INICIO f_param_format (index, text)
    copiar el nombre (flash) + ','
    n = n + f_format_fixed (G_PARAMS [index], decimals, &text [n]) // (modificado, Paso 1.5)
    devolver el largo del texto
FIN f_param_format
```

- **Modificada (Paso 1.5):** el número lo escribe `f_format_fixed`, factorizada de acá para compartirla con el TLM. Mismo resultado.

<span style="color:green">=============================================================</span>
