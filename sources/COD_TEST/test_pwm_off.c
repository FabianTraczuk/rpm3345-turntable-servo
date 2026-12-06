/*
 * test_pwm_off.c - Prueba suelta: corta el PWM 5 s despues de autorizar el rele
 *
 * Igual que main.c, pero a los 5 s de autorizar el rele llama a f_pwm_stop: PWMO queda en bajo
 * y el MOSFET tendria que apagarse. Latido, fusible, hall y telemetria siguen andando: el rele
 * queda cerrado y el monitor muestra como caen las RPM.
 */

#include "../main.h"
#include "../macros.h"
#include "../serial.h"
#include <avr/pgmspace.h>
#include "../eeprom.h"
#include "../control.h"
#include "../pwm.h"
#include "../functions.h"
#include <avr/interrupt.h>
#include <util/delay.h>

#define PWM_OFF_TIME	5000	/* ms desde que se autoriza el rele hasta cortar el PWM */

/* 1 si el jumper de DEBUG estaba puesto al arrancar */
uint8_t G_DEBUG;

/*-------------------------------------------------------------------------------------*/
int main(void)
/* Inicializa como main.c, autoriza el rele y a los 5 s corta el PWM */
{
	uint32_t t0;
	uint8_t pwm_off;

	_delay_ms(BOOT_WAIT);
	M_CONFIG_PORTS;
	f_eeprom_load();
	M_CONFIG_TIMER_2;
	M_ENABLE_TIMER_2;
	M_CONFIG_HALL;
	M_ENABLE_HALL;
	G_SPEED_NOW = (uint8_t)G_PARAMS[P_START_SPD];
	M_LED_RPM(G_SPEED_NOW);
	f_pwm_init();

	G_DEBUG = 0;
	if (M_DEBUG_JUMPER)
	{
		G_DEBUG = 1;
		f_serial_init();
	}

	f_control_fuse();
	f_control_start();
	f_rele_onoff(RELAY_ON, ORIGIN_BOOT);
	sei();
	if (G_DEBUG)
	{
		f_serial_send_ack();
	}

	t0 = f_get_ms();	/* el rele se autorizo recien */
	pwm_off = 0;
	for (;;)
	{
		f_control_heartbeat();
		f_control_period();
		f_control_fuse();
		f_control_button();
		if (!pwm_off && (f_get_ms() - t0 >= PWM_OFF_TIME))
		{
			f_pwm_stop();	/* PWMO en bajo: el MOSFET tiene que apagarse */
			pwm_off = 1;
		}
		if (G_DEBUG)
		{
			f_serial_wait_for();
			f_serial_telemetry();
		}
	}
}
