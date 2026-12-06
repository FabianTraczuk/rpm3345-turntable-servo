/*
 * eeprom.c - Parametros en RAM y su copia en EEPROM con CRC
 *
 * EEPROM: [count (1 byte)] [valores, 4 bytes c/u] [CRC16 (2 bytes)]
 * Despues, la huella de los imanes: [magnets (1 byte)] [huella, 2 bytes x HALL_RING_SIZE]
 * [CRC16 (2 bytes)]
 */

#include "main.h"
#include <avr/pgmspace.h>
#include <avr/eeprom.h>
#include <util/crc16.h>
#include <stdlib.h>
#include <string.h>
#include "eeprom.h"
#include "functions.h"

/* Direcciones en la EEPROM */
#define EE_COUNT	((uint8_t *)0)
#define EE_VALUES	((void *)1)
#define EE_CRC	((uint16_t *)(1 + sizeof(G_PARAMS)))
#define EE_FP_MAGNETS	((uint8_t *)(3 + sizeof(G_PARAMS)))
#define EE_FP	((void *)(4 + sizeof(G_PARAMS)))
#define EE_FP_CRC	((uint16_t *)(4 + sizeof(G_PARAMS) + 2 * HALL_RING_SIZE))

/* Tabla de parametros: nombre, minimo, maximo, default, decimales, marcas.
 * El orden es el de los P_* de main.h. Se agregan a medida que se usan */
const param_row_t PARAM_TABLE[PARAM_COUNT] PROGMEM =
{
	{ "START_SPD", 33, 45, 33, 0, PF_CHOICE },
	{ "RPM33", 30000, 36000, 33333, 3, 0 },
	{ "RPM45", 42000, 48000, 45000, 3, 0 },
	{ "MAGNETS", 1, 12, 8, 0, PF_STOP },
	{ "DUTY33", 0, 255, 80, 0, 0 },	/* duty de partida para 33: se ajusta con SET */
	{ "DUTY45", 0, 255, 109, 0, 0 },	/* duty de partida para 45: se ajusta con SET */
	{ "KP", 0, 10000, 1200, 0, 0 },	/* ganancia proporcional del PI (estimada, iman a iman) */
	{ "KI", 0, 10000, 150, 0, 0 },	/* ganancia integral del PI (estimada, iman a iman) */
};

int32_t G_PARAMS[PARAM_COUNT];
uint8_t G_EEPROM_BAD;

static void f_eeprom_save(void);

/*-------------------------------------------------------------------------------------*/
void f_eeprom_load(void)
/* Carga los parametros de la EEPROM a RAM. Si la cantidad o el CRC no coinciden (vacia,
 * corrupta o tabla cambiada), carga los defaults y los graba. La llama main, siempre */
{
	uint8_t count;
	uint16_t crc;
	uint16_t i;
	uint8_t *p;

	count = eeprom_read_byte(EE_COUNT);
	eeprom_read_block(G_PARAMS, EE_VALUES, sizeof(G_PARAMS));

	crc = _crc16_update(0xFFFF, count);	/* CRC16 de count + G_PARAMS */
	p = (uint8_t *)G_PARAMS;
	for (i = 0; i < sizeof(G_PARAMS); i++)
	{
		crc = _crc16_update(crc, p[i]);
	}

	if ((count != PARAM_COUNT) || (crc != eeprom_read_word(EE_CRC)))
	{
		f_eeprom_defaults();	/* vacia, corrupta o tabla cambiada */
		G_EEPROM_BAD = 1;
	}
}

/*-------------------------------------------------------------------------------------*/
void f_eeprom_defaults(void)
/* Vuelve a los valores de fabrica y los graba */
{
	uint8_t i;

	for (i = 0; i < PARAM_COUNT; i++)
	{
		G_PARAMS[i] = (int32_t)pgm_read_dword(&PARAM_TABLE[i].def);
	}
	f_eeprom_save();
}

/*-------------------------------------------------------------------------------------*/
void f_eeprom_set(uint8_t index, int32_t value)
/* Cambia un parametro en RAM y lo graba. No valida: el valor ya viene controlado */
{
	G_PARAMS[index] = value;
	f_eeprom_save();
}

/*-------------------------------------------------------------------------------------*/
static void f_eeprom_save(void)
/* Graba la tabla entera con su CRC. update solo escribe los bytes que cambiaron (~3,3 ms
 * cada uno): un SET frena el lazo ~20 ms, las ISR siguen andando */
{
	uint16_t crc;
	uint16_t i;
	uint8_t *p;

	eeprom_update_byte(EE_COUNT, PARAM_COUNT);
	eeprom_update_block(G_PARAMS, EE_VALUES, sizeof(G_PARAMS));

	crc = _crc16_update(0xFFFF, PARAM_COUNT);	/* CRC16 de count + G_PARAMS */
	p = (uint8_t *)G_PARAMS;
	for (i = 0; i < sizeof(G_PARAMS); i++)
	{
		crc = _crc16_update(crc, p[i]);
	}
	eeprom_update_word(EE_CRC, crc);
}

/*-------------------------------------------------------------------------------------*/
static uint16_t f_eeprom_fp_crc(int16_t *fp, uint8_t magnets)
/* CRC16 de magnets + la huella */
{
	uint16_t crc;
	uint8_t i;
	uint8_t *p;

	crc = _crc16_update(0xFFFF, magnets);
	p = (uint8_t *)fp;
	for (i = 0; i < 2 * HALL_RING_SIZE; i++)
	{
		crc = _crc16_update(crc, p[i]);
	}
	return crc;
}

/*-------------------------------------------------------------------------------------*/
uint8_t f_eeprom_fp_load(int16_t *fp, uint8_t magnets)
/* Carga la huella de los imanes. Devuelve 1 si es valida: CRC bien y calibrada con la misma
 * cantidad de imanes. Si no, 0 (hay que calibrar) */
{
	uint8_t stored;

	stored = eeprom_read_byte(EE_FP_MAGNETS);
	eeprom_read_block(fp, EE_FP, 2 * HALL_RING_SIZE);
	if ((stored != magnets) || (f_eeprom_fp_crc(fp, stored) != eeprom_read_word(EE_FP_CRC)))
	{
		return 0;
	}
	return 1;
}

/*-------------------------------------------------------------------------------------*/
void f_eeprom_fp_save(int16_t *fp, uint8_t magnets)
/* Graba la huella de los imanes con su CRC */
{
	eeprom_update_byte(EE_FP_MAGNETS, magnets);
	eeprom_update_block(fp, EE_FP, 2 * HALL_RING_SIZE);
	eeprom_update_word(EE_FP_CRC, f_eeprom_fp_crc(fp, magnets));
}

/*-------------------------------------------------------------------------------------*/
uint8_t f_param_find(uint8_t *name, uint8_t length)
/* Busca el parametro por nombre. Devuelve su indice, o PARAM_NONE. El largo tiene que
 * coincidir: RPM no encuentra RPM33 */
{
	uint8_t i;

	if (length >= PARAM_NAME_SIZE)
	{
		return PARAM_NONE;
	}
	for (i = 0; i < PARAM_COUNT; i++)
	{
		if ((strncmp_P((char *)name, PARAM_TABLE[i].name, length) == 0) && (pgm_read_byte(&PARAM_TABLE[i].name[length]) == '\0'))
		{
			return i;
		}
	}
	return PARAM_NONE;
}

/*-------------------------------------------------------------------------------------*/
uint8_t f_param_parse(uint8_t *text, uint8_t length, uint8_t decimals, int32_t *value)
/* Texto a entero en unidades de la resolucion, sin punto flotante: con decimals = 3,
 * 33.4 -> 33400 y 33.3336 -> 33334. RES_OK o RES_ERR_SYNTAX */
{
	uint8_t i;
	uint8_t c;
	uint8_t negative;
	uint8_t dot;
	uint8_t seen;
	uint8_t digits;
	uint8_t taken;
	uint8_t extra;
	uint8_t round_up;
	uint8_t error;
	int32_t mag;

	i = 0;
	negative = 0;
	dot = 0;
	seen = 0;
	digits = 0;
	taken = 0;
	extra = 0;
	round_up = 0;
	error = 0;
	mag = 0;

	if ((length > 0) && (text[0] == '-'))
	{
		negative = 1;	/* negativo, se saltea */
		i = 1;
	}
	for (; i < length; i++)
	{
		c = text[i];
		if ((c == '.') && !dot)
		{
			dot = 1;
		}
		else if ((c >= '0') && (c <= '9'))
		{
			seen = 1;
			if (dot && (taken == decimals))
			{
				if (!extra && (c >= '5'))
				{
					round_up = 1;	/* la primera cifra de mas redondea */
				}
				extra = 1;	/* el resto se ignora */
			}
			else if (digits >= 9)
			{
				error = 1;	/* no entra en int32 */
			}
			else
			{
				mag = mag * 10 + (c - '0');
				digits++;
				if (dot)
				{
					taken++;
				}
			}
		}
		else
		{
			error = 1;	/* algo que no es cifra */
		}
	}
	while (taken < decimals)
	{
		if (digits >= 9)
		{
			error = 1;
			break;
		}
		mag = mag * 10;	/* faltan decimales: ceros */
		digits++;
		taken++;
	}

	if (error || !seen)
	{
		return RES_ERR_SYNTAX;
	}
	mag = mag + round_up;
	*value = negative ? -mag : mag;
	return RES_OK;
}

/*-------------------------------------------------------------------------------------*/
uint8_t f_param_format(uint8_t index, uint8_t *text)
/* Arma nombre,valor para el PAR (ej. RPM33,33.333 ; TB_CORR,-150). text de
 * PARAM_TEXT_SIZE bytes. Devuelve el largo, sin el 0 final */
{
	uint8_t n;
	char c;

	n = 0;
	c = pgm_read_byte(&PARAM_TABLE[index].name[0]);
	while (c != '\0')
	{
		text[n] = c;	/* el nombre, de la flash */
		n++;
		c = pgm_read_byte(&PARAM_TABLE[index].name[n]);
	}
	text[n] = ',';
	n++;
	n = n + f_format_fixed(G_PARAMS[index], pgm_read_byte(&PARAM_TABLE[index].decimals), &text[n]);
	return n;
}
