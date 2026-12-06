/*
 * isrs.c - Todas las ISR
 */

#include "main.h"
#include "macros.h"
#include "serial.h"
#include "isrs.h"
#include <avr/interrupt.h>

/* Milisegundos desde el arranque. Contador libre: todo se mide por diferencia */
volatile uint32_t G_MS_TICKS_ISR;

/* Ultimo pulso del Hall: timestamp en unidades de 4 us y bandera de pulso nuevo */
volatile uint32_t G_HALL_STAMP_ISR;
volatile uint8_t G_HALL_NEW_ISR;

/* Duty del PWM en 8.8: parte entera y fraccion (los escribe f_pwm_set_duty, juntos) y el
 * acumulador del reparto (solo ISR_pwm) */
volatile uint8_t G_PWM_INT_ISR;
volatile uint8_t G_PWM_FRAC_ISR;
volatile uint8_t G_PWM_ACC_ISR;

/*-------------------------------------------------------------------------------------*/
ISR(ISR_tick)
/* Cada 1 ms: no es el overflow del Timer2 sino la comparacion en CTC (OCR2A = 249,
 * prescaler 64: 250 pasos de 4 us). Solo cuenta. El uint32 da la vuelta a los 49,7 dias;
 * todo se mide por diferencia sin signo, asi que no importa */
{
	G_MS_TICKS_ISR++;
}

/*-------------------------------------------------------------------------------------*/
ISR(ISR_hall)
/* Flanco de subida en HALL (PD3): paso un iman. Arma el timestamp con resolucion de 4 us
 * (ms x TICKS_PER_MS + TCNT2). Si el Timer2 paso de 249 a 0 pero ISR_tick todavia no corrio,
 * el flag sigue levantado y TCNT2 vale poco: el contador de ms esta atrasado, se suma 1 */
{
	uint8_t count;
	uint32_t ms;

	count = M_TIMER2_COUNT;
	ms = G_MS_TICKS_ISR;
	if (M_TIMER2_PENDING && (count < TICKS_PER_MS / 2))
	{
		ms++;	/* el tick paso pero ISR_tick todavia no corrio */
	}
	G_HALL_STAMP_ISR = ms * TICKS_PER_MS + count;
	G_HALL_NEW_ISR = 1;
}

/*-------------------------------------------------------------------------------------*/
ISR(ISR_pwm)
/* Desborde del Timer0, una vez por ciclo del PWM (62,5 kHz). Reparte la fraccion del duty:
 * en 256 ciclos salen FRAC ciclos con INT + 1, el promedio es INT + FRAC / 256. OCR0A tiene
 * doble buffer: lo cargado sale en el ciclo siguiente. INT + 1 no pasa de 255: con INT = 255
 * la fraccion es 0 (PWM_DUTY_MAX) */
{
	uint8_t acc;

	acc = G_PWM_ACC_ISR + G_PWM_FRAC_ISR;	/* uint8: da la vuelta */
	if (acc < G_PWM_FRAC_ISR)
	{
		M_PWM_DUTY(G_PWM_INT_ISR + 1);	/* se paso de 255: el escalon de arriba */
	}
	else
	{
		M_PWM_DUTY(G_PWM_INT_ISR);
	}
	G_PWM_ACC_ISR = acc;
}

/*-------------------------------------------------------------------------------------*/
ISR(ISR_empty_data)
/* El registro de envio quedo vacio. Saca un byte del buffer por vez; al terminar
 * habilita ISR_tx_done */
{
	if (G_COMM_INDEX_ISR < G_COMM_LENGTH_ISR)
	{
		M_USART_SEND(G_COMM_BUFFER_ISR[G_COMM_INDEX_ISR]);
		G_COMM_INDEX_ISR++;
	}
	else
	{
		M_DISABLE_EMPTY_DATA_INT;	/* ya se cargo el ultimo byte */
		M_ENABLE_TX_DONE_INT;
	}
}

/*-------------------------------------------------------------------------------------*/
ISR(ISR_rx)
/* Llego un byte. Lo lee siempre (eso baja el flag) y el semaforo dice que hacer con el */
{
	uint8_t data;

	data = M_USART_READ;
	G_COMM_RX_STAMP_ISR = G_MS_TICKS_ISR;	/* ms de este byte, para el timeout */
	switch (G_COMM_STATE_ISR)
	{
		case COMM_IDLE:
			if (data == 0xFE)
			{
				G_COMM_STATE_ISR = COMM_ON_RX;	/* posible inicio */
			}
			break;

		case COMM_ON_RX:
			if (data == 0xFE)
			{
				G_COMM_STATE_ISR = COMM_ON_FRAME;	/* inicio confirmado */
				G_COMM_INDEX_ISR = 0;
			}
			else
			{
				G_COMM_STATE_ISR = COMM_IDLE;	/* era basura */
			}
			break;

		case COMM_ON_FRAME:
			G_COMM_BUFFER_ISR[G_COMM_INDEX_ISR] = data;
			G_COMM_INDEX_ISR++;
			if ((G_COMM_INDEX_ISR == 2) && (G_COMM_BUFFER_ISR[1] > COMM_MAX_DATA))
			{
				G_COMM_STATE_ISR = COMM_IDLE;	/* longitud imposible */
			}
			else if ((G_COMM_INDEX_ISR > 2) && (G_COMM_INDEX_ISR == G_COMM_BUFFER_ISR[1] + 5))
			{
				/* CMD + LONGITUD + DATOS + CHKSUM + END: los dos ultimos tienen que ser el END */
				if ((G_COMM_BUFFER_ISR[G_COMM_INDEX_ISR - 2] == 0xFF) && (G_COMM_BUFFER_ISR[G_COMM_INDEX_ISR - 1] == 0xFF))
				{
					G_COMM_STATE_ISR = COMM_READY;	/* frame completo */
				}
				else
				{
					G_COMM_STATE_ISR = COMM_IDLE;	/* END fuera de lugar */
				}
			}
			break;

		default:	/* COMM_ON_TX o COMM_READY: el byte se descarta */
			break;
	}
}

/*-------------------------------------------------------------------------------------*/
ISR(ISR_tx_done)
/* Salio el ultimo bit del ultimo byte. La linea queda libre para que responda la PC */
{
	M_DISABLE_TX_DONE_INT;
	G_COMM_STATE_ISR = COMM_IDLE;
}
