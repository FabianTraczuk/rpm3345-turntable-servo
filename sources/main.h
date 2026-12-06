/*
 * main.h - Pines y constantes generales
 *
 * Regulador de velocidad para giradiscos con motor DC. ATmega328 a 16 MHz con cristal.
 * Cada pin: <NET>_DDR, <NET>_PORT, <NET>_BIT; las entradas ademas <NET>_PIN.
 */

#ifndef MAIN_H_
#define MAIN_H_

#ifndef F_CPU
#define F_CPU	16000000UL
#endif

/* Pasos del Timer2 por ms, con prescaler 64: 16 MHz / 64 / 1000 = 250 (uno cada 4 us). El tick
 * de 1 ms sale de aca: si cambia el cristal, se cambia solo F_CPU */
#define TICKS_PER_MS	(F_CPU / 64 / 1000)

#include <avr/io.h>
#include <stdint.h>

/* ---------- Puerto B ---------- */

/* Fusible del motor, divisor entre fusible y rele (entrada) */
#define FUSE_DDR	DDRB
#define FUSE_PORT	PORTB
#define FUSE_PIN	PINB
#define FUSE_BIT	PB2

/* ---------- Puerto C ---------- */

/* Latido al watchdog analogico (salida) */
#define PULSE_DDR	DDRC
#define PULSE_PORT	PORTC
#define PULSE_BIT	PC0

/* Pulsador 33/45 a masa (entrada, pull-up interno) */
#define SW_RPM_DDR	DDRC
#define SW_RPM_PORT	PORTC
#define SW_RPM_PIN	PINC
#define SW_RPM_BIT	PC3

/* Tono del disco patron, al ADC4, centrado en 2,5 V (entrada analogica) */
#define AUDIO_DDR	DDRC
#define AUDIO_PORT	PORTC
#define AUDIO_BIT	PC4

/* LED de error por parpadeos (salida) */
#define LERR_DDR	DDRC
#define LERR_PORT	PORTC
#define LERR_BIT	PC5

/* ---------- Puerto D ---------- */

/* RX del USART, desde el MAX232 (entrada) */
#define CIN_DDR	DDRD
#define CIN_PORT	PORTD
#define CIN_PIN	PIND
#define CIN_BIT	PD0

/* TX del USART, hacia el MAX232 (salida) */
#define COUT_DDR	DDRD
#define COUT_PORT	PORTD
#define COUT_BIT	PD1

/* Sobrecorriente, INT0 (entrada) */
#define OVRC_DDR	DDRD
#define OVRC_PORT	PORTD
#define OVRC_PIN	PIND
#define OVRC_BIT	PD2

/* Sensor Hall, INT1 (entrada) */
#define HALL_DDR	DDRD
#define HALL_PORT	PORTD
#define HALL_PIN	PIND
#define HALL_BIT	PD3

/* Autorizacion del rele (salida, pull-down externo) */
#define RELAY_DDR	DDRD
#define RELAY_PORT	PORTD
#define RELAY_BIT	PD4

/* Jumper de debug a masa (entrada, pull-up interno) */
#define DEBUG_DDR	DDRD
#define DEBUG_PORT	PORTD
#define DEBUG_PIN	PIND
#define DEBUG_BIT	PD5

/* PWM del motor, OC0A (salida, pull-down externo en el gate) */
#define PWMO_DDR	DDRD
#define PWMO_PORT	PORTD
#define PWMO_BIT	PD6

/* LED de velocidad (salida) */
#define LED_RPM_DDR	DDRD
#define LED_RPM_PORT	PORTD
#define LED_RPM_BIT	PD7

/* ---------- Arranque ---------- */

#define BOOT_WAIT	2000	/* ms al arrancar, antes que nada: ruido del encendido */

/* ---------- Rele ---------- */

/* mode de f_rele_onoff */
#define RELAY_OFF	0
#define RELAY_ON	1

/* origen de f_rele_onoff: quien pide */
#define ORIGIN_BOOT	0	/* fin de la inicializacion */
#define ORIGIN_FAULT	1	/* entrada en falla */

/* ---------- Hall ---------- */

#define HALL_RING_SIZE	12	/* maximo de imanes: el rango de MAGNETS */

/* ---------- PWM y lazo de velocidad ---------- */

#define PWM_DUTY_MAX	0xFF00	/* duty maximo en 8.8: 255,0 (con la parte entera en 255 la fraccion es 0) */
#define CTRL_SHIFT	8	/* corrimiento de error x KP y error x KI */
#define CTRL_ERROR_MAX	100000L	/* us: recorte del error; x 10000 entra en int32 */
#define CTRL_LOCK_SHIFT	5	/* ventana de ST_STARTUP a ST_RUN: |error| < vuelta objetivo / 32 (3,1 %) */
#define CTRL_STARTUP_REVS	2	/* vueltas maximas en ST_STARTUP: despues entra el PI igual */
#define CTRL_REV_SHIFT	2	/* sin iman identificado (mide la vuelta entera, mas lenta): KP y KI / 4 */

/* Huella de los imanes: desvio de MAGNETS x tramo respecto de la vuelta, fraccion en Q15.
 * Se calibra una vez, se guarda en EEPROM y en cada arranque se identifica cada iman */
#define FP_DEV_MAX	65000L	/* us: recorte del desvio; << 15 entra en int32 */
#define FP_MAX	1000	/* recorte de una muestra (3 %) */

/* Estados de la huella (G_FP_STATE) */
#define FP_NONE	0	/* sin cargar: la carga f_control_start */
#define FP_CAL	1	/* calibrando */
#define FP_ID	2	/* identificando que iman es cada uno */
#define FP_LOCKED	3	/* identificados: el PI mide iman a iman */

#define CAL_SETTLE_REVS	5	/* calibracion: vueltas de asentamiento en RUN y en la ventana */
#define CAL_REVS	32	/* calibracion: vueltas promediadas, en dos mitades */
#define CAL_TOL	32	/* calibracion: diferencia maxima entre mitades por iman (Q15, ~0,1 %) */
#define CAL_UNIQUE	100	/* calibracion: desvio medio minimo contra cada rotacion (Q15, ~0,3 %) */
#define ID_MAX	80	/* identificacion: desvio medio maximo con la rotacion correcta (Q15, ~0,25 %) */
#define ID_NONE	0xFF	/* identificacion: sin candidato de la vuelta anterior */

/* ---------- Fallas ---------- */

/* Codigos de G_FAULT_CODE: el numero es la cantidad de parpadeos de LERR, va por el FLT y el
 * monitor lo traduce */
#define FAULT_1_FUSE	1	/* fusible quemado */
#define FAULT_2_OVERCURRENT	2	/* sobrecorriente. EN ESPERA: leer OVRC */
#define FAULT_3_STOPPED	3	/* P: plato quieto con el PWM andando */
#define FAULT_4_OVERSPEED	4	/* H: sobrevelocidad */
#define FAULT_5_UNDERSPEED	5	/* L: subvelocidad sostenida */

/* Fallas del hall: tiempos que se tiene que sostener la condicion (el cepillado del disco no
 * es falla) */
#define FAULT_P_TIME	3000UL	/* ms sin pulsos del hall */
#define FAULT_L_TIME	20000UL	/* ms por debajo del rango: mas de 20 s es falla */
#define FAULT_SPEED_PCT	15UL	/* % de velocidad de menos para L */

/* Sobrevelocidad: umbrales fijos por encima de la maxima (45), sin importar la velocidad
 * elegida. Vuelta >= OVER_ALERT_RPM: alerta; con la alerta, una vuelta completa despues
 * >= OVER_FAULT_RPM: falla 4. En milesimas de RPM, como RPM33 / RPM45 */
#define OVER_ALERT_RPM	48000UL
#define OVER_FAULT_RPM	49000UL

/* Hall erratico: con los imanes identificados, la vuelta tiene que seguir coincidiendo con la
 * huella */
#define LOCK_MAX	250	/* desvio medio maximo (Q15, ~0,75 %: el triple de ID_MAX, por el cepillo) */
#define LOCK_BAD_REVS	2	/* vueltas seguidas que no coinciden: identificar de nuevo */

/* ---------- LED de error (LERR) ---------- */

#define LED_ON_TIME	250	/* ms prendido de cada parpadeo de falla */
#define LED_OFF_TIME	250	/* ms apagado entre parpadeos */
#define LED_PAUSE_TIME	2500	/* ms apagado entre series */

/* Dibujos de LERR (G_LED_MODE) */
#define LED_OFF	0
#define LED_CAL	1
#define LED_FAULT	2

/* ---------- Comunicacion ---------- */

#define BAUD_RATE	38400UL
#define COMM_BUFFER_SIZE	128
#define COMM_MAX_DATA	121
#define COMM_BYTE_TIMEOUT	20	/* ms sin bytes con un frame a medias: se descarta */
#define COMM_ANSWER_TIMEOUT	200	/* ms esperando respuesta: despues se asume que no hay PC */
#define COMM_RETRIES	3	/* reintentos ante NAK */
#define HEARTBEAT_TIME	500	/* ms entre latidos (TLM) */

/* Estados del semaforo G_COMM_STATE_ISR */
#define COMM_IDLE	0
#define COMM_ON_TX	1
#define COMM_ON_RX	2
#define COMM_ON_FRAME	3
#define COMM_READY	4

/* Codigos de comando (CMD) del protocolo */
#define CMD_OK	0x01
#define CMD_ERR	0x02
#define CMD_NAK	0x03
#define CMD_TLM	0x04
#define CMD_ADC	0x05
#define CMD_FLT	0x06
#define CMD_PAR	0x07
#define CMD_GETONE	0x08
#define CMD_GETALL	0x09
#define CMD_SET	0x0A
#define CMD_RUN	0x0B
#define CMD_SPEED	0x0C
#define CMD_STOP	0x0D
#define CMD_RESET	0x0E
#define CMD_DEFAULTS	0x0F
#define CMD_CAL	0x10	/* calibrar la huella de los imanes */
#define CMD_LAST	CMD_CAL	/* ultimo de la tabla: los CMD van seguidos desde 0x01 */

/* Lo que devuelve cada f_cmd_*: que se responde */
#define RES_NONE	0	/* no se responde: terminales, o la funcion ya respondio */
#define RES_OK	1
#define RES_ERR_SYNTAX	2	/* desde aca, en el orden de ERR_TEXT */
#define RES_ERR_NAME	3
#define RES_ERR_RANGE	4
#define RES_ERR_STATE	5
#define RES_ERR_CMD	6

/* Estados del equipo (G_STATE). El numero es el bit de la mascara SM_* */
#define ST_STARTUP	0	/* arrancando */
#define ST_RUN	1	/* andando */
#define ST_STOP	2	/* standby */
#define ST_FAULT	3	/* falla */

/* Mascara de estados de la tabla de comandos, un bit por estado */
#define SM_STARTUP	0x01
#define SM_RUN	0x02
#define SM_STOP	0x04
#define SM_FAULT	0x08
#define SM_ALL	0x0F

/* ---------- Parametros ---------- */

#define PARAM_COUNT	8	/* filas de PARAM_TABLE (eeprom.c). Al cambiar, la EEPROM vuelve a los defaults */
#define PARAM_NONE	0xFF	/* f_param_find no lo encontro */
#define PARAM_NAME_SIZE	10	/* el nombre mas largo (9) + el 0 */
#define PARAM_TEXT_SIZE	24	/* nombre,valor: 9 + , + - + 10 cifras + . + 1 de sobra */
#define GETALL_OFF	0xFF	/* no hay GETALL en curso */

/* Indices de PARAM_TABLE: se agregan a medida que se usan */
#define P_START_SPD	0
#define P_RPM33	1
#define P_RPM45	2
#define P_MAGNETS	3
#define P_DUTY33	4	/* duty de partida para 33 */
#define P_DUTY45	5	/* duty de partida para 45 */
#define P_KP	6	/* ganancia proporcional del PI */
#define P_KI	7	/* ganancia integral del PI */

/* Marcas de la fila de un parametro */
#define PF_CHOICE	0x01	/* solo valen el minimo o el maximo (START_SPD: 33 o 45) */
#define PF_STOP	0x02	/* solo se cambia con el PWM parado */

#endif	/* MAIN_H_ */
