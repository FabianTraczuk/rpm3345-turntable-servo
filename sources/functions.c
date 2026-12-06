/*
 * functions.c - Funciones de uso compartido
 */

#include "main.h"
#include "isrs.h"
#include "functions.h"
#include <util/atomic.h>
#include <stdlib.h>

/*-------------------------------------------------------------------------------------*/
uint32_t f_get_ms(void)
/* Devuelve los ms desde el arranque. Unica forma de leer G_MS_TICKS_ISR desde el lazo: el
 * uint32 se lee de a un byte y si ISR_tick entra en el medio sale mitad viejo, mitad nuevo */
{
	uint32_t ms;

	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		ms = G_MS_TICKS_ISR;
	}
	return ms;
}

/*-------------------------------------------------------------------------------------*/
uint8_t f_format_fixed(int32_t value, uint8_t decimals, uint8_t *text)
/* Escribe un entero con signo como decimal: (33333, 3) -> 33.333 ; (-500, 2) -> -5.00 ;
 * (-150, 0) -> -150. No escribe el 0 final: devuelve el largo y quien llama sigue a
 * continuacion. La usan f_param_format y f_serial_telemetry */
{
	uint8_t n;
	uint8_t i;
	uint32_t mag;
	uint32_t scale;
	uint32_t frac;

	n = 0;
	if (value < 0)
	{
		text[n] = '-';
		n++;
		mag = -value;
	}
	else
	{
		mag = value;
	}

	scale = 1;
	for (i = 0; i < decimals; i++)
	{
		scale = scale * 10;
	}
	ultoa(mag / scale, (char *)&text[n], 10);	/* parte entera */
	while (text[n] != '\0')
	{
		n++;
	}

	if (decimals > 0)
	{
		text[n] = '.';
		n++;
		frac = mag % scale;
		for (i = decimals; i > 0; i--)
		{
			text[n + i - 1] = '0' + (frac % 10);	/* con ceros a la izquierda */
			frac = frac / 10;
		}
		n = n + decimals;
	}
	return n;
}
