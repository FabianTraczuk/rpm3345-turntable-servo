/*
 * control.c - El lazo de velocidad
 *
 * Estado, velocidad, pulsador 33/45, rele, medicion del hall y el PI sobre la vuelta del plato
 */

#include "main.h"
#include "macros.h"
#include "pwm.h"
#include "functions.h"
#include "isrs.h"
#include <avr/pgmspace.h>
#include "eeprom.h"
#include "control.h"
#include <util/atomic.h>
#include <stdlib.h>

uint8_t G_STATE = ST_STOP;	/* arranca en standby */
uint8_t G_SPEED_NOW;
uint8_t G_FAULT_CODE;
uint8_t G_FAULT_FLT_NEW;
uint32_t G_PULSE_MS;	/* ms de la ultima conmutacion de PULSE */
uint32_t G_HALL_RING[HALL_RING_SIZE];	/* ultima marca de cada iman (4 us) */
uint8_t G_HALL_INDEX;	/* iman que va a pasar ahora */
uint8_t G_HALL_PULSES;	/* pulsos registrados hasta completar la primera vuelta */
uint32_t G_HALL_PREV_STAMP;	/* marca del iman anterior (4 us), para el tramo */
uint32_t G_HALL_PERIOD;	/* vuelta completa desde el ultimo iman, en us */
uint32_t G_HALL_SEGMENT;	/* tramo desde el iman anterior, en us */
uint8_t G_HALL_MAGNET;	/* numero de iman del ultimo periodo */
uint8_t G_HALL_PERIOD_NEW;	/* 1 = hay un periodo para el TLM */
uint8_t G_CTRL_NEW;	/* 1 = hay una vuelta nueva para el PI */
uint32_t G_CTRL_TARGET;	/* vuelta objetivo de la velocidad actual, us */
int32_t G_CTRL_INTEGRAL;	/* integral del PI en 16.16 (1/65536 de cuenta de duty) */
int32_t G_CTRL_FF[2];	/* duty de partida aprendido de 33 y 45, 16.16; 0 = tomarlo de la EEPROM */
int32_t G_CTRL_MEASURE;	/* vuelta para el PI, us: iman a iman con huella, o la vuelta entera */
uint8_t G_CTRL_STARTUP_N;	/* mediciones en ST_STARTUP, para el plazo */
int16_t G_FP[HALL_RING_SIZE];	/* huella de cada iman fisico, Q15 */
uint8_t G_FP_STATE = FP_NONE;	/* FP_NONE, FP_CAL, FP_ID, FP_LOCKED */
uint8_t G_FP_OFFSET;	/* iman fisico = iman de llegada + G_FP_OFFSET */
uint16_t G_CAL_N;	/* calibracion: muestras en la ventana */
int32_t G_CAL_SUM[2][HALL_RING_SIZE];	/* calibracion: suma de cada iman en cada mitad */
int16_t G_FP_SAMPLE[HALL_RING_SIZE];	/* muestras de la vuelta en curso (identificacion y hall erratico) */
uint8_t G_ID_N;	/* identificacion: muestras de la vuelta en curso */
uint8_t G_ID_LAST = ID_NONE;	/* identificacion: rotacion de la vuelta anterior */
uint32_t G_HALL_LAST_MS;	/* ms del ultimo pulso del hall, para la falla P */
uint8_t G_OVER_ALERT;	/* 1 = alerta de sobrevelocidad: una vuelta paso OVER_ALERT_RPM */
uint8_t G_OVER_N;	/* sobrevelocidad: mediciones desde la ultima evaluacion, hasta una vuelta */
uint8_t G_FAULT_PERIOD_NEW;	/* 1 = vuelta nueva para f_control_faults */
uint8_t G_UNDER_ON;	/* falla L: la condicion esta */
uint32_t G_UNDER_T0;	/* falla L: desde que ms */
uint8_t G_LOCK_N;	/* hall erratico: muestras de la vuelta */
uint8_t G_LOCK_BAD;	/* hall erratico: vueltas seguidas que no coinciden */
uint8_t G_LED_MODE = LED_OFF;	/* LERR: dibujo actual */
uint8_t G_LED_COUNT;	/* LERR: medios parpadeos que faltan de la serie */
uint32_t G_LED_T0;	/* LERR: ms del ultimo cambio */
uint16_t G_LED_WAIT;	/* LERR: ms hasta el proximo cambio */

/*-------------------------------------------------------------------------------------*/
static void f_control_identify(void)
/* Pide identificar los imanes contra la huella guardada. La llaman f_control_start (huella
 * valida) y f_control_lock_sample (la numeracion se corrio) */
{
	G_FP_STATE = FP_ID;
	G_ID_N = 0;
	G_ID_LAST = ID_NONE;
	G_LOCK_N = 0;
	G_LOCK_BAD = 0;
}

/*-------------------------------------------------------------------------------------*/
void f_control_apply(void)
/* Carga el duty de partida, la vuelta objetivo del PI con su integral en ese duty, y el LED de
 * G_SPEED_NOW. El duty de partida es el aprendido de esa velocidad; si no hay, DUTY33 / DUTY45
 * de la EEPROM. Si estaba en ST_RUN vuelve a ST_STARTUP */
{
	int32_t rpm;
	uint8_t idx;

	idx = M_SPEED_INDEX(G_SPEED_NOW);
	if (G_SPEED_NOW == 33)
	{
		rpm = G_PARAMS[P_RPM33];
	}
	else
	{
		rpm = G_PARAMS[P_RPM45];
	}
	if (G_CTRL_FF[idx] == 0)
	{
		G_CTRL_FF[idx] = G_PARAMS[P_DUTY33 + idx] << 16;	/* sin aprender: el de la EEPROM */
	}
	G_CTRL_TARGET = M_RPM_TO_PERIOD(rpm);	/* vuelta objetivo, us */
	G_CTRL_INTEGRAL = G_CTRL_FF[idx];	/* el PI arranca del duty de partida */
	G_CTRL_STARTUP_N = 0;
	f_pwm_set_duty((uint16_t)(G_CTRL_INTEGRAL >> 8));
	if (G_STATE == ST_RUN)
	{
		G_STATE = ST_STARTUP;	/* espera entrar en la ventana */
	}
	M_LED_RPM(G_SPEED_NOW);
}

/*-------------------------------------------------------------------------------------*/
static void f_control_learn(void)
/* Guarda la integral como duty de partida de la velocidad actual. Solo en ST_RUN: es el duty
 * con que el PI la estaba sosteniendo. La llaman f_control_standby y f_control_speed */
{
	if (G_STATE == ST_RUN)
	{
		G_CTRL_FF[M_SPEED_INDEX(G_SPEED_NOW)] = G_CTRL_INTEGRAL;
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_start(void)
/* ARRANCAR: el motor en G_SPEED_NOW. La llama main al terminar la inicializacion y
 * f_cmd_run (solo en ST_STOP). En falla no arranca. Carga la huella de la EEPROM para
 * identificar los imanes; si no hay valida, calibra */
{
	if (G_STATE == ST_FAULT)
	{
		return;
	}
	G_HALL_PULSES = 0;	/* la vuelta de antes de parar no vale: se mide de nuevo */
	G_HALL_LAST_MS = f_get_ms();	/* la falla P cuenta desde el arranque */
	if (G_FP_STATE == FP_CAL)
	{
		G_CAL_N = 0;	/* la calibracion empieza de nuevo */
	}
	else if (f_eeprom_fp_load(G_FP, (uint8_t)G_PARAMS[P_MAGNETS]))
	{
		f_control_identify();	/* huella valida: identificar cada iman */
	}
	else
	{
		f_control_calibrate();	/* sin huella valida: calibrar */
	}
	f_control_apply();
	f_pwm_start();
	G_STATE = ST_STARTUP;	/* EN ESPERA: la rampa */
}

/*-------------------------------------------------------------------------------------*/
void f_control_standby(void)
/* STANDBY. La llama f_cmd_stop (en ST_STARTUP y ST_RUN) */
{
	f_control_learn();	/* el duty con que venia, para el proximo arranque */
	f_pwm_stop();
	G_STATE = ST_STOP;
}

/*-------------------------------------------------------------------------------------*/
void f_control_speed(void)
/* CAMBIAR VELOCIDAD: pasa a la otra. La llama f_control_switch cuando el interruptor no
 * coincide con la velocidad actual */
{
	f_control_learn();	/* el duty de la que deja, para cuando vuelva */
	if (G_SPEED_NOW == 33)
	{
		G_SPEED_NOW = 45;
	}
	else
	{
		G_SPEED_NOW = 33;
	}
	f_control_apply();
}

/*-------------------------------------------------------------------------------------*/
void f_control_switch(void)
/* Interruptor 33/45: cerrado = 33, abierto = 45. Manda siempre: si su posicion no coincide
 * con la velocidad actual, cambia. El antirrebote es por hardware */
{
	uint8_t speed;

	speed = M_SW_RPM_SPEED;
	if (speed != G_SPEED_NOW)
	{
		f_control_speed();
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_heartbeat(void)
/* Latido al watchdog analogico: conmuta PULSE una vez por ms (cuadrada de 500 Hz). Va en el
 * lazo, no en una ISR: si el lazo se cuelga, el latido para y la bomba de carga abre el rele */
{
	uint32_t now;

	now = f_get_ms();
	if (now != G_PULSE_MS)
	{
		G_PULSE_MS = now;
		M_PULSE_TOGGLE;
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_calibrate(void)
/* Pide calibrar la huella de los imanes. La llaman f_control_start (sin huella valida en la
 * EEPROM), f_cmd_cal y f_cmd_set al cambiar MAGNETS. La calibracion corre sola en ST_RUN */
{
	G_FP_STATE = FP_CAL;
	G_CAL_N = 0;
	G_LOCK_N = 0;
	G_LOCK_BAD = 0;
}

/*-------------------------------------------------------------------------------------*/
static void f_control_cal_sample(int32_t sample, uint8_t a, uint8_t magnets)
/* Calibracion: con la vuelta en la ventana, CAL_SETTLE_REVS vueltas de asentamiento y despues
 * CAL_REVS vueltas sumadas en dos mitades. Si cada iman coincide entre mitades (CAL_TOL) y
 * ninguna rotacion se parece a la huella (CAL_UNIQUE), la graba y queda identificada: el iman
 * fisico es el de llegada. Si no, o si sale de la ventana, empieza de nuevo */
{
	uint16_t settle;
	uint16_t total;
	uint8_t i;
	uint8_t k;
	uint8_t ok;
	int32_t ha;
	int32_t hb;
	int32_t e;

	if ((G_STATE != ST_RUN) || (labs((int32_t)G_HALL_PERIOD - (int32_t)G_CTRL_TARGET) >= (int32_t)(G_CTRL_TARGET >> CTRL_LOCK_SHIFT)))
	{
		G_CAL_N = 0;	/* fuera de la ventana: de nuevo */
		return;
	}
	settle = (uint16_t)CAL_SETTLE_REVS * magnets;
	total = settle + (uint16_t)CAL_REVS * magnets;
	G_CAL_N++;
	if (G_CAL_N <= settle)
	{
		if (G_CAL_N == settle)
		{
			for (i = 0; i < HALL_RING_SIZE; i++)
			{
				G_CAL_SUM[0][i] = 0;	/* empieza a sumar limpio */
				G_CAL_SUM[1][i] = 0;
			}
		}
		return;
	}
	if (G_CAL_N <= settle + (uint16_t)(CAL_REVS / 2) * magnets)
	{
		G_CAL_SUM[0][a] += sample;	/* primera mitad */
	}
	else
	{
		G_CAL_SUM[1][a] += sample;	/* segunda mitad */
	}
	if (G_CAL_N < total)
	{
		return;
	}
	ok = 1;
	for (i = 0; i < magnets; i++)
	{
		ha = G_CAL_SUM[0][i] / (CAL_REVS / 2);
		hb = G_CAL_SUM[1][i] / (CAL_REVS / 2);
		if (labs(ha - hb) > CAL_TOL)
		{
			ok = 0;	/* las mitades no coinciden */
		}
		G_FP[i] = (int16_t)((ha + hb) / 2);
	}
	for (k = 1; k < magnets; k++)
	{
		e = 0;
		for (i = 0; i < magnets; i++)
		{
			e += labs((int32_t)G_FP[i] - G_FP[(i + k) % magnets]);
		}
		if (e < (int32_t)CAL_UNIQUE * magnets)
		{
			ok = 0;	/* una rotacion se parece: no se podria identificar */
		}
	}
	if (ok)
	{
		f_eeprom_fp_save(G_FP, magnets);
		G_FP_OFFSET = 0;	/* el iman fisico es el de llegada */
		G_FP_STATE = FP_LOCKED;
	}
	G_CAL_N = 0;	/* listo, o de nuevo */
}

/*-------------------------------------------------------------------------------------*/
static int32_t f_control_fp_error(uint8_t k, uint8_t magnets)
/* Desvio de la vuelta guardada en G_FP_SAMPLE contra la huella rotada k (muestra i contra el
 * iman fisico i + k), descontando el corrimiento parejo de la vuelta (la media): acelerar o
 * frenar, cepillo incluido, corre todas las muestras igual y no cuenta. Un pulso perdido o de
 * mas desordena el dibujo y si cuenta */
{
	int32_t mean;
	int32_t e;
	uint8_t i;
	uint8_t p;

	mean = 0;
	for (i = 0; i < magnets; i++)
	{
		mean += G_FP_SAMPLE[i];
	}
	mean = mean / magnets;
	e = 0;
	p = k;
	for (i = 0; i < magnets; i++)
	{
		e += labs((int32_t)G_FP_SAMPLE[i] - mean - G_FP[p]);
		p++;
		if (p >= magnets)
		{
			p = 0;
		}
	}
	return e;
}

/*-------------------------------------------------------------------------------------*/
static void f_control_id_sample(int32_t sample, uint8_t a, uint8_t magnets)
/* Identificacion: guarda la vuelta y la compara contra las MAGNETS rotaciones de la huella
 * (f_control_fp_error). La mejor tiene que quedar bajo ID_MAX y la segunda al menos al doble;
 * si dos vueltas seguidas dan la misma rotacion, queda identificada */
{
	uint8_t k;
	uint8_t best;
	int32_t e;
	int32_t e1;
	int32_t e2;

	G_FP_SAMPLE[a] = (int16_t)sample;	/* por orden de llegada */
	G_ID_N++;
	if (G_ID_N < magnets)
	{
		return;
	}
	best = 0;
	e1 = INT32_MAX;
	e2 = INT32_MAX;
	for (k = 0; k < magnets; k++)
	{
		e = f_control_fp_error(k, magnets);	/* rotacion k: iman fisico = llegada + k */
		if (e < e1)
		{
			e2 = e1;
			e1 = e;
			best = k;
		}
		else if (e < e2)
		{
			e2 = e;
		}
	}
	if ((e1 < (int32_t)ID_MAX * magnets) && (e2 >= 2 * e1))
	{
		if (best == G_ID_LAST)
		{
			G_FP_OFFSET = best;	/* dos vueltas iguales: identificados */
			G_FP_STATE = FP_LOCKED;
		}
		G_ID_LAST = best;
	}
	else
	{
		G_ID_LAST = ID_NONE;
	}
	G_ID_N = 0;
}

/*-------------------------------------------------------------------------------------*/
static void f_control_lock_sample(int32_t sample, uint8_t p, uint8_t magnets)
/* Hall erratico: con los imanes identificados, guarda la vuelta y vigila que siga coincidiendo
 * con la huella (f_control_fp_error, sin el corrimiento parejo). Un pulso perdido o de mas
 * desordena el dibujo. LOCK_BAD_REVS vueltas seguidas fuera de LOCK_MAX: identifica de nuevo.
 * No es falla */
{
	G_FP_SAMPLE[p] = (int16_t)sample;	/* por iman fisico */
	G_LOCK_N++;
	if (G_LOCK_N < magnets)
	{
		return;
	}
	if (f_control_fp_error(0, magnets) >= (int32_t)LOCK_MAX * magnets)
	{
		G_LOCK_BAD++;	/* vuelta que no coincide */
	}
	else
	{
		G_LOCK_BAD = 0;
	}
	G_LOCK_N = 0;
	if (G_LOCK_BAD >= LOCK_BAD_REVS)
	{
		f_control_identify();	/* la numeracion se corrio */
	}
}

/*-------------------------------------------------------------------------------------*/
static void f_control_measure(uint8_t magnets)
/* Vuelta para el PI. Con los imanes identificados, iman a iman: MAGNETS x tramo, corregido por
 * la huella de ese iman (su desvio respecto de la vuelta, Q15). Si no, la vuelta entera, y la
 * muestra va a la calibracion o a la identificacion */
{
	int32_t dev;
	int32_t sample;
	uint8_t a;
	uint8_t p;

	a = G_HALL_MAGNET;	/* iman por orden de llegada */
	dev = (int32_t)(G_HALL_SEGMENT * magnets) - (int32_t)G_HALL_PERIOD;	/* us de vuelta */
	dev = M_CLAMP(dev, -FP_DEV_MAX, FP_DEV_MAX);
	sample = (dev << 15) / (int32_t)G_HALL_PERIOD;
	sample = M_CLAMP(sample, -FP_MAX, FP_MAX);
	if (G_FP_STATE == FP_LOCKED)
	{
		p = a + G_FP_OFFSET;	/* iman fisico */
		if (p >= magnets)
		{
			p = p - magnets;
		}
		G_CTRL_MEASURE = (int32_t)(G_HALL_SEGMENT * magnets) - (int32_t)(((int64_t)G_FP[p] * G_HALL_PERIOD) >> 15);	/* 64 bits: con el plato lento la vuelta es larga */
		f_control_lock_sample(sample, p, magnets);	/* hall erratico */
		return;
	}
	if (G_FP_STATE == FP_CAL)
	{
		f_control_cal_sample(sample, a, magnets);
	}
	else if (G_FP_STATE == FP_ID)
	{
		f_control_id_sample(sample, a, magnets);
	}
	G_CTRL_MEASURE = (int32_t)G_HALL_PERIOD;	/* sin identificar: la vuelta entera */
}

/*-------------------------------------------------------------------------------------*/
void f_control_period(void)
/* Mide la vuelta del plato: cada iman contra si mismo una vuelta antes (el espaciado irregular
 * se cancela solo) y el tramo desde el iman anterior (la huella del espaciado). Una medicion
 * por pulso. Esqueleto: sin ventana de periodo valido ni pulsos perdidos */
{
	uint32_t stamp;
	uint8_t magnets;

	if (!G_HALL_NEW_ISR)
	{
		return;
	}
	ATOMIC_BLOCK(ATOMIC_RESTORESTATE)
	{
		stamp = G_HALL_STAMP_ISR;
		G_HALL_NEW_ISR = 0;
	}
	magnets = (uint8_t)G_PARAMS[P_MAGNETS];
	G_HALL_SEGMENT = (stamp - G_HALL_PREV_STAMP) * 4;	/* us desde el iman anterior */
	G_HALL_PREV_STAMP = stamp;
	G_HALL_LAST_MS = f_get_ms();	/* para la falla P */
	if (G_HALL_PULSES >= magnets)
	{
		G_HALL_PERIOD = (stamp - G_HALL_RING[G_HALL_INDEX]) * 4;	/* vuelta completa, us */
		G_HALL_MAGNET = G_HALL_INDEX;
		G_HALL_PERIOD_NEW = 1;	/* para el TLM */
		f_control_measure(magnets);	/* huella y vuelta para el PI */
		G_CTRL_NEW = 1;	/* para f_control_update */
		G_FAULT_PERIOD_NEW = 1;	/* para la sobrevelocidad */
	}
	else
	{
		G_HALL_PULSES++;	/* todavia no hay una vuelta */
	}
	G_HALL_RING[G_HALL_INDEX] = stamp;
	G_HALL_INDEX++;
	if (G_HALL_INDEX >= magnets)
	{
		G_HALL_INDEX = 0;
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_update(void)
/* El lazo de velocidad: un PI sobre la vuelta del plato, una correccion por iman. En
 * ST_STARTUP sigue el duty de partida hasta que la vuelta cae en la ventana, o como mucho
 * CTRL_STARTUP_REVS vueltas; ahi pasa a ST_RUN. Sin los imanes identificados mide la vuelta
 * entera (mas lenta) y las ganancias van / 4; calibrando, el duty queda fijo. Error en us,
 * integral y salida en 16.16 */
{
	int32_t error;
	int32_t out;
	int32_t kp;
	int32_t ki;
	uint8_t magnets;

	if (!G_CTRL_NEW)
	{
		return;
	}
	G_CTRL_NEW = 0;
	magnets = (uint8_t)G_PARAMS[P_MAGNETS];
	error = G_CTRL_MEASURE - (int32_t)G_CTRL_TARGET;	/* + = lento */
	if (G_STATE == ST_STARTUP)
	{
		if (G_CTRL_STARTUP_N < 255)
		{
			G_CTRL_STARTUP_N++;
		}
		if ((labs(error) >= (int32_t)(G_CTRL_TARGET >> CTRL_LOCK_SHIFT)) && (G_CTRL_STARTUP_N < CTRL_STARTUP_REVS * magnets))
		{
			return;	/* todavia lejos: sigue el duty de partida */
		}
		G_STATE = ST_RUN;	/* entro en la ventana o se cumplio el plazo */
	}
	else if (G_STATE != ST_RUN)
	{
		return;	/* ST_STOP o ST_FAULT */
	}
	if ((G_FP_STATE == FP_CAL) && (G_CAL_N >= (uint16_t)CAL_SETTLE_REVS * magnets))
	{
		return;	/* calibrando: duty fijo, el PI no toca nada */
	}
	kp = G_PARAMS[P_KP];
	ki = G_PARAMS[P_KI];
	if (G_FP_STATE != FP_LOCKED)
	{
		kp = kp >> CTRL_REV_SHIFT;	/* sin identificar: la vuelta entera, mas lenta */
		ki = ki >> CTRL_REV_SHIFT;
	}
	error = M_CLAMP(error, -CTRL_ERROR_MAX, CTRL_ERROR_MAX);
	G_CTRL_INTEGRAL += (error * ki) >> CTRL_SHIFT;
	G_CTRL_INTEGRAL = M_CLAMP(G_CTRL_INTEGRAL, 0, (int32_t)PWM_DUTY_MAX << 8);	/* anti-windup */
	out = G_CTRL_INTEGRAL + ((error * kp) >> CTRL_SHIFT);
	out = M_CLAMP(out, 0, (int32_t)PWM_DUTY_MAX << 8);
	f_pwm_set_duty((uint16_t)(out >> 8));	/* 16.16 a 8.8 */
}

/*-------------------------------------------------------------------------------------*/
void f_control_fuse(void)
/* Lee FUSE: alto = fusible sano. La llama main antes de arrancar el motor y en cada vuelta
 * del lazo. Entra en falla una sola vez: despues ya esta en ST_FAULT */
{
	if (!M_FUSE_OK && (G_STATE != ST_FAULT))
	{
		f_control_fault(FAULT_1_FUSE);
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_overcurrent(void)
/* Lee OVRC: alto = sobrecorriente. El corte lo hace el hardware (el LM393 enclavado abre el
 * rele); el micro se entera y queda en falla 2. La llama main antes de arrancar el motor y en
 * cada vuelta del lazo. Por lectura: OVRC queda enclavada, no se pierde */
{
	if (M_OVRC_FAULT && (G_STATE != ST_FAULT))
	{
		f_control_fault(FAULT_2_OVERCURRENT);
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_fault(uint8_t code)
/* ENTRAR EN FALLA: corta el PWM, desautoriza el rele y queda en ST_FAULT. No se sale sola:
 * solo apagando el equipo. Los parpadeos de LERR por codigo los hace f_control_led */
{
	f_pwm_stop();
	f_rele_onoff(RELAY_OFF, ORIGIN_FAULT);
	G_STATE = ST_FAULT;
	G_FAULT_CODE = code;	/* FAULT_n: n = parpadeos de LERR */
	G_FAULT_FLT_NEW = 1;	/* FLT por el serie */
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_control_sustained(uint8_t cond, uint8_t *on, uint32_t *t0, uint32_t now, uint32_t time)
/* Devuelve 1 si la condicion se sostiene hace time ms. on y t0 son de cada falla. Asi el
 * cepillado del disco o el sobrepaso al levantarlo no disparan una falla */
{
	if (!cond)
	{
		*on = 0;	/* se corto: la cuenta vuelve a cero */
		return 0;
	}
	if (!*on)
	{
		*on = 1;
		*t0 = now;	/* empieza a contar */
		return 0;
	}
	return (now - *t0) >= time;
}

/*-------------------------------------------------------------------------------------*/
static uint8_t f_control_overspeed(void)
/* Sobrevelocidad, con cada vuelta nueva. Umbrales fijos por encima de la maxima, sin importar
 * la velocidad elegida: una vuelta >= OVER_ALERT_RPM levanta la alerta (el TLM la avisa). Con
 * la alerta, una vuelta completa despues: >= OVER_FAULT_RPM devuelve 1 (falla); por debajo de
 * OVER_ALERT_RPM se estabilizo y la baja; entre los dos, sigue y mira la proxima vuelta */
{
	if (!G_OVER_ALERT)
	{
		if (G_HALL_PERIOD <= M_RPM_TO_PERIOD(OVER_ALERT_RPM))
		{
			G_OVER_ALERT = 1;	/* paso de 48: alerta */
			G_OVER_N = 0;
		}
		return 0;
	}
	G_OVER_N++;
	if (G_OVER_N < (uint8_t)G_PARAMS[P_MAGNETS])
	{
		return 0;	/* todavia no hay una vuelta completa nueva */
	}
	G_OVER_N = 0;
	if (G_HALL_PERIOD <= M_RPM_TO_PERIOD(OVER_FAULT_RPM))
	{
		return 1;	/* paso de 49: falla */
	}
	if (G_HALL_PERIOD > M_RPM_TO_PERIOD(OVER_ALERT_RPM))
	{
		G_OVER_ALERT = 0;	/* se estabilizo */
	}
	return 0;
}

/*-------------------------------------------------------------------------------------*/
void f_control_faults(void)
/* Fallas del hall: P plato quieto (ningun pulso en FAULT_P_TIME), H sobrevelocidad por encima
 * de la maxima (f_control_overspeed, vuelta a vuelta), L por debajo del rango (FAULT_SPEED_PCT
 * sostenido FAULT_L_TIME, solo en ST_RUN). En falla, en cada vuelta vuelve a cortar el PWM y
 * desautorizar el rele */
{
	uint32_t now;

	if (G_STATE == ST_FAULT)
	{
		f_pwm_stop();	/* en falla: se reafirma en cada vuelta, aunque ya esten apagados */
		f_rele_onoff(RELAY_OFF, ORIGIN_FAULT);
		return;
	}
	if ((G_STATE != ST_STARTUP) && (G_STATE != ST_RUN))
	{
		G_OVER_ALERT = 0;
		G_FAULT_PERIOD_NEW = 0;
		G_UNDER_ON = 0;
		return;
	}
	now = f_get_ms();
	if (now - G_HALL_LAST_MS >= FAULT_P_TIME)
	{
		f_control_fault(FAULT_3_STOPPED);	/* P: plato quieto */
		return;
	}
	if (G_FAULT_PERIOD_NEW)
	{
		G_FAULT_PERIOD_NEW = 0;
		if (f_control_overspeed())
		{
			f_control_fault(FAULT_4_OVERSPEED);	/* H: por encima de la maxima */
			return;
		}
	}
	if (G_STATE != ST_RUN)
	{
		G_UNDER_ON = 0;	/* en ST_STARTUP L no vale */
		return;
	}
	if (f_control_sustained(G_HALL_PERIOD * (100 - FAULT_SPEED_PCT) > G_CTRL_TARGET * 100, &G_UNDER_ON, &G_UNDER_T0, now, FAULT_L_TIME))
	{
		f_control_fault(FAULT_5_UNDERSPEED);	/* L: mas de 15 % lento */
	}
}

/*-------------------------------------------------------------------------------------*/
void f_control_led(void)
/* LED de error por parpadeos, sin bloquear. En falla: G_FAULT_CODE parpadeos de LED_ON_TIME /
 * LED_OFF_TIME y LED_PAUSE_TIME apagado, hasta que se resetee el micro. Calibrando la huella:
 * fijo prendido. Si no, apagado. G_LED_COUNT cuenta medios parpadeos */
{
	uint32_t now;
	uint8_t mode;

	now = f_get_ms();
	if (G_STATE == ST_FAULT)
	{
		mode = LED_FAULT;
	}
	else if (G_FP_STATE == FP_CAL)
	{
		mode = LED_CAL;
	}
	else
	{
		mode = LED_OFF;
	}
	if (mode != G_LED_MODE)
	{
		G_LED_MODE = mode;	/* cambio de dibujo: arranca de cero */
		G_LED_COUNT = 0;
		G_LED_T0 = now;
		G_LED_WAIT = 0;
		M_LERR_OFF;
	}
	if (mode == LED_OFF)
	{
		return;
	}
	if (now - G_LED_T0 < G_LED_WAIT)
	{
		return;
	}
	G_LED_T0 = now;
	if (mode == LED_CAL)
	{
		M_LERR_ON;	/* calibrando: fijo prendido, no se confunde con ninguna falla */
		return;
	}
	if (G_LED_COUNT == 0)
	{
		G_LED_COUNT = 2 * G_FAULT_CODE;	/* empieza la serie */
	}
	G_LED_COUNT--;
	if (G_LED_COUNT & 1)
	{
		M_LERR_ON;
		G_LED_WAIT = LED_ON_TIME;
	}
	else
	{
		M_LERR_OFF;
		if (G_LED_COUNT == 0)
		{
			G_LED_WAIT = LED_PAUSE_TIME;	/* fin de la serie */
		}
		else
		{
			G_LED_WAIT = LED_OFF_TIME;
		}
	}
}

/*-------------------------------------------------------------------------------------*/
void f_rele_onoff(uint8_t mode, uint8_t origin)
/* Unico lugar donde se activa o desactiva la autorizacion del rele. En falla nunca autoriza:
 * solo se sale apagando el equipo. EN ESPERA: las demas reglas segun el origen */
{
	(void)origin;
	if ((mode == RELAY_ON) && (G_STATE != ST_FAULT))
	{
		M_RELAY_ALLOW;
	}
	else
	{
		M_RELAY_DENY;
	}
}
