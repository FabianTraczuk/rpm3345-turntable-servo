/*
 * serial.c - Capa de comunicacion (RS232 via MAX232, solo con el jumper de DEBUG)
 */

#include "main.h"
#include "macros.h"
#include "serial.h"
#include "isrs.h"
#include "functions.h"
#include <avr/pgmspace.h>
#include "eeprom.h"
#include "control.h"
#include "pwm.h"
#include <util/atomic.h>
#include <stdlib.h>

/* Frame del OK (ACK): fijo, vive en la flash.
 * START, CMD OK, LONGITUD 0 (sin datos), CHKSUM (CMD ^ LONGITUD = 0x01), END */
const uint8_t ACK_FRAME[] PROGMEM = { 0xFE, 0xFE, CMD_OK, 0x00, CMD_OK ^ 0x00, 0xFF, 0xFF };

/* Frame del NAK: igual que el OK, con CMD NAK */
const uint8_t NAK_FRAME[] PROGMEM = { 0xFE, 0xFE, CMD_NAK, 0x00, CMD_NAK ^ 0x00, 0xFF, 0xFF };

/* Motivos del ERR, en el orden de los RES_ERR_* (desde RES_ERR_SYNTAX) */
const char ERR_TEXT[][7] PROGMEM = { "SYNTAX", "NAME", "RANGE", "STATE", "CMD" };

/* Los comandos que recibe el micro. Todos con la misma firma: reciben los DATOS y devuelven
 * RES_OK, RES_NONE o RES_ERR_*. En el esqueleto no hacen nada */
static uint8_t f_cmd_ok(uint8_t *data, uint8_t length);
static uint8_t f_cmd_err(uint8_t *data, uint8_t length);
static uint8_t f_cmd_nak(uint8_t *data, uint8_t length);
static uint8_t f_cmd_invalid(uint8_t *data, uint8_t length);
static uint8_t f_cmd_getone(uint8_t *data, uint8_t length);
static uint8_t f_cmd_getall(uint8_t *data, uint8_t length);
static uint8_t f_cmd_set(uint8_t *data, uint8_t length);
static uint8_t f_cmd_run(uint8_t *data, uint8_t length);
static uint8_t f_cmd_speed(uint8_t *data, uint8_t length);
static uint8_t f_cmd_stop(uint8_t *data, uint8_t length);
static uint8_t f_cmd_reset(uint8_t *data, uint8_t length);
static uint8_t f_cmd_defaults(uint8_t *data, uint8_t length);
static uint8_t f_cmd_cal(uint8_t *data, uint8_t length);

/* Fila de la tabla de comandos */
typedef struct
{
	uint8_t cmd;	/* el CMD que tiene que estar en esta fila */
	uint8_t states;	/* estados en que se acepta (SM_*) */
	uint8_t (*func)(uint8_t *data, uint8_t length);	/* la funcion que lo atiende */
} cmd_row_t;

/* Tabla de comandos, en la flash. El CMD es el indice: fila CMD - 1 */
const cmd_row_t CMD_TABLE[] PROGMEM =
{
	{ CMD_OK, SM_ALL, f_cmd_ok },
	{ CMD_ERR, SM_ALL, f_cmd_err },
	{ CMD_NAK, SM_ALL, f_cmd_nak },
	{ CMD_TLM, SM_ALL, f_cmd_invalid },
	{ CMD_ADC, SM_ALL, f_cmd_invalid },
	{ CMD_FLT, SM_ALL, f_cmd_invalid },
	{ CMD_PAR, SM_ALL, f_cmd_invalid },
	{ CMD_GETONE, SM_ALL, f_cmd_getone },
	{ CMD_GETALL, SM_ALL, f_cmd_getall },
	{ CMD_SET, SM_ALL, f_cmd_set },
	{ CMD_RUN, SM_STOP, f_cmd_run },
	{ CMD_SPEED, SM_STARTUP | SM_RUN | SM_STOP, f_cmd_speed },
	{ CMD_STOP, SM_STARTUP | SM_RUN, f_cmd_stop },
	{ CMD_RESET, SM_ALL, f_cmd_reset },
	{ CMD_DEFAULTS, SM_ALL, f_cmd_defaults },
	{ CMD_CAL, SM_STARTUP | SM_RUN | SM_STOP, f_cmd_cal },
};

/* Buffer unico para RX y TX, compartido con las ISR */
volatile uint8_t G_COMM_BUFFER_ISR[COMM_BUFFER_SIZE];
volatile uint8_t G_COMM_INDEX_ISR;
volatile uint8_t G_COMM_LENGTH_ISR;
volatile uint8_t G_COMM_STATE_ISR;
volatile uint32_t G_COMM_RX_STAMP_ISR;	/* ms del ultimo byte recibido, para el timeout */

/* Copia del ultimo frame transmitido, para reintentos ante NAK. Solo la usa el lazo */
uint8_t G_COMM_LAST_FRAME[COMM_BUFFER_SIZE];
uint8_t G_COMM_LAST_LENGTH;

/* Espera de respuesta, latido y reintentos. Solo los usa el lazo */
uint8_t G_COMM_WAITING;	/* 1 = el micro mando algo no terminal y espera respuesta */
uint8_t G_COMM_RETRIES;	/* reintentos ya hechos ante NAK */
uint32_t G_COMM_TX_T0;	/* ms en que se mando lo que se espera */
uint32_t G_HEARTBEAT_T0;	/* ms del ultimo latido */
uint8_t G_GETALL_INDEX = GETALL_OFF;	/* parametro que va por el GETALL; GETALL_OFF = ninguno */

/*-------------------------------------------------------------------------------------*/
void f_serial_init(void)
/* Deja la comunicacion lista para recibir. La llama main solo con el jumper de DEBUG
 * puesto, antes de sei() */
{
	M_CONFIG_USART;	/* 38400 baudios, 8N1 */

	G_COMM_INDEX_ISR = 0;	/* buffer vacio */
	G_COMM_LENGTH_ISR = 0;
	G_COMM_STATE_ISR = COMM_IDLE;

	M_ENABLE_USART;	/* prende transmisor y receptor */
	M_USART_FLUSH;	/* vacia el receptor: un byte viejo dispararia la interrupcion en el sei() */
	M_ENABLE_RX_INT;	/* interrupcion por byte recibido */
}

/*-------------------------------------------------------------------------------------*/
void f_serial_send_ack(void)
/* Manda el OK. Se puede llamar en cualquier momento */
{
	uint8_t i;

	for (i = 0; i < sizeof(ACK_FRAME); i++)
	{
		G_COMM_BUFFER_ISR[i] = pgm_read_byte(&ACK_FRAME[i]);	/* de la flash al buffer */
	}
	f_serial_start_tx(sizeof(ACK_FRAME));
}

/*-------------------------------------------------------------------------------------*/
void f_serial_send_nak(void)
/* Manda el NAK: el frame llego danado (CHKSUM mal) */
{
	uint8_t i;

	for (i = 0; i < sizeof(NAK_FRAME); i++)
	{
		G_COMM_BUFFER_ISR[i] = pgm_read_byte(&NAK_FRAME[i]);	/* de la flash al buffer */
	}
	f_serial_start_tx(sizeof(NAK_FRAME));
}

/*-------------------------------------------------------------------------------------*/
void f_serial_send_err(uint8_t res)
/* Manda ERR con el motivo en texto. Solo trae el motivo de la flash; el frame lo arma
 * f_serial_send. Pisa lo recibido: ya se interpreto */
{
	uint8_t text[7];
	uint8_t n;

	n = 0;
	text[0] = pgm_read_byte(&ERR_TEXT[res - RES_ERR_SYNTAX][0]);
	while (text[n] != '\0')
	{
		n++;
		text[n] = pgm_read_byte(&ERR_TEXT[res - RES_ERR_SYNTAX][n]);	/* de la flash */
	}
	f_serial_send(CMD_ERR, text, n);
}

/*-------------------------------------------------------------------------------------*/
void f_serial_send(uint8_t cmd, uint8_t *data, uint8_t length)
/* Arma el frame entero y lo transmite. En TX el buffer es el frame con START: [0..1] START,
 * [2] CMD, [3] LONGITUD, [4..] DATOS, CHKSUM, END. Si el CMD no es terminal, espera respuesta.
 * Quien llama verifica antes que la linea este libre (COMM_IDLE) */
{
	uint8_t i;
	uint8_t chk;

	G_COMM_BUFFER_ISR[0] = 0xFE;	/* START */
	G_COMM_BUFFER_ISR[1] = 0xFE;
	G_COMM_BUFFER_ISR[2] = cmd;
	G_COMM_BUFFER_ISR[3] = length;
	for (i = 0; i < length; i++)
	{
		G_COMM_BUFFER_ISR[4 + i] = data[i];
	}

	chk = 0;
	for (i = 2; i < 4 + length; i++)
	{
		chk ^= G_COMM_BUFFER_ISR[i];	/* XOR de CMD + LONGITUD + DATOS */
	}
	G_COMM_BUFFER_ISR[4 + length] = chk;
	G_COMM_BUFFER_ISR[5 + length] = 0xFF;	/* END */
	G_COMM_BUFFER_ISR[6 + length] = 0xFF;

	if ((cmd != CMD_OK) && (cmd != CMD_ERR) && (cmd != CMD_NAK))
	{
		G_COMM_WAITING = 1;	/* no terminal: espera respuesta */
		G_COMM_RETRIES = 0;
		G_COMM_TX_T0 = f_get_ms();
	}
	f_serial_start_tx(length + 7);
}

/*-------------------------------------------------------------------------------------*/
void f_serial_start_tx(uint8_t length)
/* Lo comun a todo envio: arranca la transmision del frame cargado en G_COMM_BUFFER_ISR.
 * Desde aca la ISR de registro vacio saca los bytes sola */
{
	uint8_t i;

	for (i = 0; i < length; i++)
	{
		G_COMM_LAST_FRAME[i] = G_COMM_BUFFER_ISR[i];	/* copia para reintentos */
	}
	G_COMM_LAST_LENGTH = length;

	G_COMM_LENGTH_ISR = length;
	G_COMM_INDEX_ISR = 0;
	G_COMM_STATE_ISR = COMM_ON_TX;

	M_ENABLE_EMPTY_DATA_INT;	/* la ISR de registro vacio empieza a sacar bytes */
}

/*-------------------------------------------------------------------------------------*/
void f_serial_rx_timeout(void)
/* Si un frame quedo a medias y pasaron COMM_BYTE_TIMEOUT ms sin bytes, descarta lo
 * recibido. Con las interrupciones cortadas: el semaforo tambien lo escribe ISR_rx */
{
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		if ((G_COMM_STATE_ISR == COMM_ON_RX) || (G_COMM_STATE_ISR == COMM_ON_FRAME))
		{
			if (G_MS_TICKS_ISR - G_COMM_RX_STAMP_ISR >= COMM_BYTE_TIMEOUT)
			{
				G_COMM_STATE_ISR = COMM_IDLE;	/* frame cortado: se descarta */
			}
		}
	}
}

/*-------------------------------------------------------------------------------------*/
void f_serial_wait_for(void)
/* Vigila el plazo de la respuesta. No bloquea: la respuesta la atiende el lazo como
 * cualquier frame. Sin respuesta en COMM_ANSWER_TIMEOUT ms, asume que no hay PC y sigue */
{
	if (G_COMM_WAITING && (f_get_ms() - G_COMM_TX_T0 >= COMM_ANSWER_TIMEOUT))
	{
		f_serial_stop_wait();	/* no hay PC: se sigue */
	}
}

/*-------------------------------------------------------------------------------------*/
void f_serial_stop_wait(void)
/* Termina la espera de respuesta y corta un GETALL en curso */
{
	G_COMM_WAITING = 0;
	G_GETALL_INDEX = GETALL_OFF;
}

/*-------------------------------------------------------------------------------------*/
void f_serial_telemetry(void)
/* Manda el FLT si lo pidio una falla; si no, el TLM con periodo cuando hay una vuelta nueva
 * del hall, y si no, el latido cada HEARTBEAT_TIME ms, para darle turno a la PC. No manda si
 * espera respuesta o la linea esta ocupada: lo pendiente sale en la vuelta siguiente.
 * Campos: 1 ms, 2 estado, 3 velocidad, 4 iman, 5 vuelta (us), 6 tramo (us), 7 duty (8.8),
 * 8 vuelta que usa el PI (us, iman a iman), 9 huella (FP_*), 10 alerta de sobrevelocidad; 4 a 6
 * y 8 solo con periodo, en el latido vacios */
{
	uint8_t text[56];	/* 10 + 1 + 2 + 2 + 7 + 7 + 5 + 8 + 1 + 1 + 9 comas + el 0 = 55 */
	uint8_t n;
	uint8_t period;

	if (G_COMM_WAITING || (G_COMM_STATE_ISR != COMM_IDLE))
	{
		return;	/* no se pisa nada */
	}
	if (G_FAULT_FLT_NEW)
	{
		G_FAULT_FLT_NEW = 0;
		n = f_format_fixed(G_FAULT_CODE, 0, text);	/* codigo: 1 a 5, los parpadeos de LERR */
		text[n] = ',';
		n++;
		ultoa(f_get_ms(), (char *)&text[n], 10);
		while (text[n] != '\0')
		{
			n++;
		}
		f_serial_send(CMD_FLT, text, n);
		return;
	}
	if (G_HALL_PERIOD_NEW)
	{
		G_HALL_PERIOD_NEW = 0;
		period = 1;
	}
	else if (f_get_ms() - G_HEARTBEAT_T0 >= HEARTBEAT_TIME)
	{
		period = 0;	/* latido */
	}
	else
	{
		return;	/* nada para mandar */
	}
	G_HEARTBEAT_T0 = f_get_ms();	/* un TLM con periodo tambien cuenta como latido */

	ultoa(G_HEARTBEAT_T0, (char *)text, 10);	/* campo 1: ms */
	n = 0;
	while (text[n] != '\0')
	{
		n++;
	}
	text[n] = ',';
	n++;
	n = n + f_format_fixed(G_STATE, 0, &text[n]);	/* campo 2: 0 STARTUP, 1 RUN, 2 STOP, 3 FAULT */
	text[n] = ',';
	n++;
	n = n + f_format_fixed(G_SPEED_NOW, 0, &text[n]);	/* campo 3: 33 o 45 */
	text[n] = ',';
	n++;
	if (period)
	{
		n = n + f_format_fixed(G_HALL_MAGNET, 0, &text[n]);	/* campo 4: numero de iman */
	}
	text[n] = ',';
	n++;
	if (period)
	{
		n = n + f_format_fixed((int32_t)G_HALL_PERIOD, 0, &text[n]);	/* campo 5: vuelta en us */
	}
	text[n] = ',';
	n++;
	if (period)
	{
		n = n + f_format_fixed((int32_t)G_HALL_SEGMENT, 0, &text[n]);	/* campo 6: tramo en us */
	}
	text[n] = ',';
	n++;
	n = n + f_format_fixed(G_PWM_DUTY, 0, &text[n]);	/* campo 7: duty que esta saliendo, 8.8 */
	text[n] = ',';
	n++;
	if (period)
	{
		n = n + f_format_fixed(G_CTRL_MEASURE, 0, &text[n]);	/* campo 8: vuelta que usa el PI, us */
	}
	text[n] = ',';
	n++;
	n = n + f_format_fixed(G_FP_STATE, 0, &text[n]);	/* campo 9: 0 sin, 1 calibrando, 2 identificando, 3 ok */
	text[n] = ',';
	n++;
	n = n + f_format_fixed(G_OVER_ALERT, 0, &text[n]);	/* campo 10: 1 = alerta de sobrevelocidad */
	f_serial_send(CMD_TLM, text, n);
}

/*-------------------------------------------------------------------------------------*/
uint8_t f_serial_get_command(void)
/* Verifica el CHKSUM del frame recibido. Mal: responde NAK y devuelve 0. Bien: devuelve
 * el CMD. En RX el buffer arranca en el CMD: [0] CMD, [1] LONGITUD, [2..] DATOS, CHKSUM */
{
	uint8_t i;
	uint8_t length;
	uint8_t chk;

	length = G_COMM_BUFFER_ISR[1];
	chk = 0;
	for (i = 0; i < length + 2; i++)
	{
		chk ^= G_COMM_BUFFER_ISR[i];	/* XOR de CMD + LONGITUD + DATOS */
	}
	if (chk != G_COMM_BUFFER_ISR[length + 2])
	{
		f_serial_send_nak();	/* llego danado */
		return 0;	/* no es ningun CMD: el lazo no hace nada mas */
	}
	return G_COMM_BUFFER_ISR[0];
}

/*-------------------------------------------------------------------------------------*/
void f_serial_process_cmd(uint8_t cmd)
/* Despacha el CMD con CMD_TABLE (fila cmd - 1) y responde segun lo que devuelve la
 * funcion: RES_OK -> OK, RES_NONE -> nada, RES_ERR_* -> ERR con el motivo */
{
	uint8_t res;
	uint8_t (*func)(uint8_t *data, uint8_t length);

	if (cmd == CMD_OK)
	{
		G_COMM_WAITING = 0;	/* llego la respuesta; si hay GETALL, sigue en f_cmd_ok */
	}
	else if (cmd != CMD_NAK)
	{
		f_serial_stop_wait();	/* contesto otra cosa: corta tambien el GETALL. Con NAK reintenta */
	}

	if ((cmd == 0) || (cmd > CMD_LAST))
	{
		res = RES_ERR_CMD;
	}
	else if (!(pgm_read_byte(&CMD_TABLE[cmd - 1].states) & (1 << G_STATE)))
	{
		res = RES_ERR_STATE;	/* no permitido en este estado */
	}
	else
	{
		func = (uint8_t (*)(uint8_t *, uint8_t))pgm_read_word(&CMD_TABLE[cmd - 1].func);
		/* Sin volatile: mientras esta en COMM_READY la ISR no toca el buffer */
		res = func((uint8_t *)&G_COMM_BUFFER_ISR[2], G_COMM_BUFFER_ISR[1]);
	}

	if (res == RES_OK)
	{
		f_serial_send_ack();
	}
	else if (res != RES_NONE)
	{
		f_serial_send_err(res);
	}

	if (G_COMM_STATE_ISR == COMM_READY)
	{
		G_COMM_STATE_ISR = COMM_IDLE;	/* nadie transmitio: libera la recepcion */
	}
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_ok(uint8_t *data, uint8_t length)
/* OK recibido. Terminal: no se responde. Si hay un GETALL en curso, el OK es por el PAR
 * anterior: manda el siguiente */
{
	uint8_t text[PARAM_TEXT_SIZE];
	uint8_t n;

	(void)data;
	(void)length;
	if (G_GETALL_INDEX != GETALL_OFF)
	{
		G_GETALL_INDEX++;
		if (G_GETALL_INDEX < PARAM_COUNT)
		{
			n = f_param_format(G_GETALL_INDEX, text);
			f_serial_send(CMD_PAR, text, n);
		}
		else
		{
			G_GETALL_INDEX = GETALL_OFF;	/* terminaron todos */
		}
	}
	return RES_NONE;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_err(uint8_t *data, uint8_t length)
/* ERR recibido. Terminal: no se responde */
{
	(void)data;
	(void)length;
	return RES_NONE;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_nak(uint8_t *data, uint8_t length)
/* NAK recibido: lo ultimo que mando el micro llego danado. Si esperaba respuesta, lo
 * retransmite identico desde G_COMM_LAST_FRAME, hasta COMM_RETRIES veces. Terminal */
{
	uint8_t i;

	(void)data;
	(void)length;
	if (G_COMM_WAITING)
	{
		if (G_COMM_RETRIES < COMM_RETRIES)
		{
			G_COMM_RETRIES++;
			for (i = 0; i < G_COMM_LAST_LENGTH; i++)
			{
				G_COMM_BUFFER_ISR[i] = G_COMM_LAST_FRAME[i];	/* la respuesta piso el buffer */
			}
			f_serial_start_tx(G_COMM_LAST_LENGTH);
			G_COMM_TX_T0 = f_get_ms();
		}
		else
		{
			f_serial_stop_wait();	/* sin mas reintentos: se descarta el frame */
		}
	}
	return RES_NONE;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_invalid(uint8_t *data, uint8_t length)
/* TLM, ADC, FLT y PAR: solo los manda el micro, no tienen por que llegarle */
{
	(void)data;
	(void)length;
	return RES_ERR_CMD;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_getone(uint8_t *data, uint8_t length)
/* GETONE nombre: responde PAR nombre,valor. PAR no es terminal: espera el OK */
{
	uint8_t text[PARAM_TEXT_SIZE];
	uint8_t index;
	uint8_t n;

	index = f_param_find(data, length);
	if (index == PARAM_NONE)
	{
		return RES_ERR_NAME;
	}
	n = f_param_format(index, text);
	f_serial_send(CMD_PAR, text, n);
	return RES_NONE;	/* ya respondio */
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_getall(uint8_t *data, uint8_t length)
/* GETALL: manda el primer PAR. Cada OK de la PC dispara el siguiente (f_cmd_ok) */
{
	uint8_t text[PARAM_TEXT_SIZE];
	uint8_t n;

	(void)data;
	(void)length;
	G_GETALL_INDEX = 0;
	n = f_param_format(0, text);
	f_serial_send(CMD_PAR, text, n);
	return RES_NONE;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_set(uint8_t *data, uint8_t length)
/* SET nombre,valor. Lo graba en EEPROM. Nunca se aplica a medias: todo se controla antes
 * de tocar nada. Fuera de rango se rechaza, no se recorta. Si es el duty de la velocidad
 * actual, lo aplica en el momento */
{
	uint8_t comma;
	uint8_t index;
	int32_t value;
	int32_t min;
	int32_t max;

	comma = 0;
	while ((comma < length) && (data[comma] != ','))
	{
		comma++;
	}
	if (comma == length)
	{
		return RES_ERR_SYNTAX;	/* no hay coma */
	}
	index = f_param_find(data, comma);
	if (index == PARAM_NONE)
	{
		return RES_ERR_NAME;
	}
	if (f_param_parse(&data[comma + 1], length - comma - 1, pgm_read_byte(&PARAM_TABLE[index].decimals), &value) != RES_OK)
	{
		return RES_ERR_SYNTAX;
	}
	min = (int32_t)pgm_read_dword(&PARAM_TABLE[index].min);
	max = (int32_t)pgm_read_dword(&PARAM_TABLE[index].max);
	if ((value < min) || (value > max))
	{
		return RES_ERR_RANGE;
	}
	if ((pgm_read_byte(&PARAM_TABLE[index].flags) & PF_CHOICE) && (value != min) && (value != max))
	{
		return RES_ERR_RANGE;	/* START_SPD: 33 o 45 */
	}
	/* EN ESPERA: PF_STOP con el PWM andando -> RES_ERR_STATE (entra con G_STATE) */
	f_eeprom_set(index, value);
	if (index == P_MAGNETS)
	{
		f_control_calibrate();	/* la huella vieja no vale con otra cantidad de imanes */
	}
	if ((index == P_DUTY33) || (index == P_DUTY45))
	{
		G_CTRL_FF[index - P_DUTY33] = 0;	/* el duty de partida vuelve a ser el de la EEPROM */
	}
	if ((((index == P_DUTY33) || (index == P_RPM33)) && (G_SPEED_NOW == 33)) || (((index == P_DUTY45) || (index == P_RPM45)) && (G_SPEED_NOW == 45)))
	{
		f_control_apply();	/* duty de partida y vuelta objetivo nuevos en el acto */
	}
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_run(uint8_t *data, uint8_t length)
/* RUN: lo mismo que MARCHA desde standby. Solo en ST_STOP (lo filtra la mascara) */
{
	(void)data;
	(void)length;
	f_control_start();
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_speed(uint8_t *data, uint8_t length)
/* SPEED 33 o SPEED 45. El interruptor 33/45 manda siempre: si la pedida es la del interruptor,
 * OK sin hacer nada (f_control_switch ya la sostiene); si es la contraria, ERR,STATE */
{
	uint8_t speed;

	if ((length == 2) && (data[0] == '3') && (data[1] == '3'))
	{
		speed = 33;
	}
	else if ((length == 2) && (data[0] == '4') && (data[1] == '5'))
	{
		speed = 45;
	}
	else
	{
		return RES_ERR_SYNTAX;
	}
	if (speed != M_SW_RPM_SPEED)
	{
		return RES_ERR_STATE;	/* el interruptor manda */
	}
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_stop(uint8_t *data, uint8_t length)
/* STOP: lo mismo que PARADA andando. En ST_STARTUP y ST_RUN (lo filtra la mascara) */
{
	(void)data;
	(void)length;
	f_control_standby();
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_reset(uint8_t *data, uint8_t length)
/* RESET. Esqueleto: no hace nada */
{
	(void)data;
	(void)length;
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_defaults(uint8_t *data, uint8_t length)
/* DEFAULTS: vuelve a los valores de fabrica y los graba */
{
	(void)data;
	(void)length;
	f_eeprom_defaults();
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_cmd_cal(uint8_t *data, uint8_t length)
/* CAL: calibrar de nuevo la huella de los imanes (por ejemplo, si se movio un iman). Corre
 * sola en ST_RUN; el TLM muestra en que esta */
{
	(void)data;
	(void)length;
	f_control_calibrate();
	return RES_OK;
}
