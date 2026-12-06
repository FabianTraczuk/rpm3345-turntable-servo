/*
 * pwm.c - El PWM del motor
 *
 * OC0A (PWMO, PD6), Timer0 fast PWM 8 bits sin prescaler: 62,5 kHz. Duty en 8.8: la fraccion
 * la reparte ISR_pwm
 */

#include "main.h"
#include "macros.h"
#include "isrs.h"
#include "pwm.h"
#include <util/atomic.h>

uint16_t G_PWM_DUTY;	/* duty que esta saliendo, 8.8, para el TLM */

/*-------------------------------------------------------------------------------------*/
void f_pwm_init(void)
/* Deja el Timer0 andando con duty 0 y la salida desconectada: PWMO queda en bajo hasta
 * f_pwm_start. ISR_pwm carga OCR0A en cada ciclo, tambien con la salida desconectada */
{
	M_CONFIG_TIMER_0;
	M_ENABLE_TIMER_0;
	M_ENABLE_PWM_INT;	/* ISR_pwm: reparte la fraccion del duty */
}

/*-------------------------------------------------------------------------------------*/
void f_pwm_set_duty(uint16_t duty)
/* Carga el duty en 8.8, de 0 a PWM_DUTY_MAX. No valida: el que llama garantiza el rango.
 * OCR0A lo carga ISR_pwm */
{
	G_PWM_DUTY = duty;
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		G_PWM_INT_ISR = (uint8_t)(duty >> 8);	/* ISR_pwm lee los dos juntos */
		G_PWM_FRAC_ISR = (uint8_t)(duty & 0xFF);
	}
}

/*-------------------------------------------------------------------------------------*/
void f_pwm_start(void)
/* Conecta OC0A al pin: el motor recibe el duty cargado */
{
	M_ENABLE_PWM_OUT;
}

/*-------------------------------------------------------------------------------------*/
void f_pwm_stop(void)
/* Desconecta OC0A: PWMO queda en bajo */
{
	M_DISABLE_PWM_OUT;
}
