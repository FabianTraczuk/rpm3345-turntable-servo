/*
 * main.c - Esqueleto del lazo principal
 *
 * Solo lo que ya existe. Cada modulo agrega lo suyo.
 */

#include "main.h"
#include "macros.h"
#include "serial.h"
#include <avr/pgmspace.h>
#include "eeprom.h"
#include "control.h"
#include "pwm.h"
#include <avr/interrupt.h>
#include <util/delay.h>

/* 1 si el jumper de DEBUG estaba puesto al arrancar */
uint8_t G_DEBUG;

/*-------------------------------------------------------------------------------------*/
int main(void)
/* Inicializa, arranca el motor y queda en el lazo principal */
{
	uint8_t cmd;

	_delay_ms(BOOT_WAIT);	/* el ruido del encendido no entra en las interrupciones */
	M_CONFIG_PORTS;	/* DEBUG y SW_RPM con pull-up, FUSE y HALL entrada, PWMO, RELAY y PULSE en bajo, LERR apagado, LED_RPM */
	f_eeprom_load();	/* parametros a RAM, siempre */
	M_CONFIG_TIMER_2;	/* tick de 1 ms */
	M_ENABLE_TIMER_2;
	M_CONFIG_HALL;	/* INT1, flanco de subida: pulso alto por iman */
	M_ENABLE_HALL;
	G_SPEED_NOW = M_SW_RPM_SPEED;	/* la posicion del interruptor: el RC ya se cargo en BOOT_WAIT */
	M_LED_RPM(G_SPEED_NOW);
	f_pwm_init();	/* Timer0 andando, duty 0, salida desconectada */

	G_DEBUG = 0;
	if (M_DEBUG_JUMPER)
	{
		G_DEBUG = 1;
		f_serial_init();
	}

	f_control_fuse();	/* fusible: antes de arrancar y de autorizar */
	f_control_overcurrent();	/* sobrecorriente: antes de arrancar y de autorizar */
	f_control_start();	/* arranca el motor en G_SPEED_NOW; en falla, no */
	f_rele_onoff(RELAY_ON, ORIGIN_BOOT);	/* todo inicializado: autoriza el rele; en falla, no */
	sei();
	if (G_DEBUG)
	{
		f_serial_send_ack();	/* la PC se entera de que el micro esta en linea */
	}


	for (;;)
	{
		f_control_heartbeat();	/* latido al watchdog analogico: sin el, el rele no cierra */
		f_control_period();	/* vuelta y tramo de cada iman */
		f_control_update();	/* PI: corrige el duty con cada vuelta nueva */
		f_control_faults();	/* fallas P, H y L; en falla reafirma PWM y rele apagados */
		f_control_led();	/* LED de error por parpadeos */
		f_control_fuse();	/* fusible */
		f_control_overcurrent();	/* sobrecorriente */
		f_control_switch();	/* interruptor 33/45 */
		if (G_DEBUG)
		{
			f_serial_rx_timeout();	/* descarta un frame cortado */
			if (G_COMM_STATE_ISR == COMM_READY)	/* llego un frame */
			{
				cmd = f_serial_get_command();
				if (cmd != 0)
				{
					f_serial_process_cmd(cmd);	/* el OK de la PC baja G_COMM_WAITING */
				}
			}
			f_serial_wait_for();	/* 200 ms sin respuesta: no hay PC, deja de esperar */
			f_serial_telemetry();	/* FLT o latido cada 500 ms */
		}
	}
}
