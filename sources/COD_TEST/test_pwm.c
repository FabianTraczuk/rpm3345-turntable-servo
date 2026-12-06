/*
 * test_pwm.c - Prueba suelta: PWM del motor y pulsador 33/45
 *
 * PWM en OC0A (PWMO, PD6), Timer0 fast PWM 8 bits sin prescaler: 16 MHz / 256 = 62,5 kHz.
 * Arranca en 33 antes del lazo; el pulsador SW_RPM (PC3) alterna 33/45 y LED_RPM (PD7) lo
 * muestra. Duty proporcional a la tension: 9 V para 33 y 12 V para 45, con fuente de 15 V.
 */

#include "../main.h"
#include <util/delay.h>

#define SUPPLY_V	15	/* fuente del motor */
#define V_33	9	/* tension media para 33 */
#define V_45	12	/* tension media para 45 */
#define DUTY_33	(255 * V_33 / SUPPLY_V)	/* 153: 60 % */
#define DUTY_45	(255 * V_45 / SUPPLY_V)	/* 204: 80 % */

/*-------------------------------------------------------------------------------------*/
static void f_set_speed(uint8_t speed)
/* Carga el duty de la velocidad y prende el LED que corresponde: PD7 en 1 = 33 */
{
	if (speed == 33)
	{
		OCR0A = DUTY_33;
		LED_RPM_PORT |= (1 << LED_RPM_BIT);
	}
	else
	{
		OCR0A = DUTY_45;
		LED_RPM_PORT &= ~(1 << LED_RPM_BIT);
	}
}

/*-------------------------------------------------------------------------------------*/
int main(void)
/* Inicializa, arranca en 33 y en el lazo atiende el pulsador. El antirrebote es por hardware */
{
	uint8_t speed;
	uint8_t pressed;
	uint8_t was_pressed;

	_delay_ms(BOOT_WAIT);	/* que todo se tranquilice */

	PWMO_PORT &= ~(1 << PWMO_BIT);	/* PWM en bajo */
	PWMO_DDR |= (1 << PWMO_BIT);
	RELAY_PORT &= ~(1 << RELAY_BIT);	/* rele sin autorizar */
	RELAY_DDR |= (1 << RELAY_BIT);
	LED_RPM_DDR |= (1 << LED_RPM_BIT);
	SW_RPM_DDR &= ~(1 << SW_RPM_BIT);	/* pulsador: entrada con pull-up */
	SW_RPM_PORT |= (1 << SW_RPM_BIT);

	TCCR0A = (1 << WGM01) | (1 << WGM00);	/* fast PWM, TOP = 0xFF */
	speed = 33;
	f_set_speed(speed);
	TCCR0A |= (1 << COM0A1);	/* OC0A no invertido al pin */
	TCCR0B = (1 << CS00);	/* sin prescaler: arranca el PWM */

	was_pressed = 0;
	RELAY_PORT |= (1 << RELAY_BIT);	/* todo inicializado: autoriza el rele */

	for (;;)
	{
		pressed = !(SW_RPM_PIN & (1 << SW_RPM_BIT));	/* pulsador a masa */
		if (pressed && !was_pressed)	/* recien apretado: cambia una vez por pulsacion */
		{
			if (speed == 33)
			{
				speed = 45;
			}
			else
			{
				speed = 33;
			}
			f_set_speed(speed);
		}
		was_pressed = pressed;
	}
}
