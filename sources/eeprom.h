/*
 * eeprom.h - Parametros en RAM y su copia en EEPROM con CRC
 *
 * Depende de main.h (PARAM_COUNT, PARAM_NAME_SIZE) y de avr/pgmspace.h:
 * en cada .c se incluye primero main.h
 */

#ifndef EEPROM_H_
#define EEPROM_H_

/* Fila de la tabla de parametros (flash). Valores en unidades de la resolucion: 33.333 -> 33333 */
typedef struct
{
	char name[PARAM_NAME_SIZE];	/* nombre del protocolo */
	int32_t min;
	int32_t max;
	int32_t def;	/* default de fabrica */
	uint8_t decimals;	/* resolucion: 3 = milesimas */
	uint8_t flags;	/* PF_CHOICE, PF_STOP */
} param_row_t;

extern const param_row_t PARAM_TABLE[PARAM_COUNT] PROGMEM;
extern int32_t G_PARAMS[PARAM_COUNT];	/* los parametros en RAM, solo el lazo */
extern uint8_t G_EEPROM_BAD;	/* 1 = EEPROM vacia o corrupta: se cargaron los defaults */

void f_eeprom_load(void);
void f_eeprom_defaults(void);
void f_eeprom_set(uint8_t index, int32_t value);
uint8_t f_param_find(uint8_t *name, uint8_t length);
uint8_t f_param_parse(uint8_t *text, uint8_t length, uint8_t decimals, int32_t *value);
uint8_t f_param_format(uint8_t index, uint8_t *text);
uint8_t f_eeprom_fp_load(int16_t *fp, uint8_t magnets);
void f_eeprom_fp_save(int16_t *fp, uint8_t magnets);

#endif	/* EEPROM_H_ */
