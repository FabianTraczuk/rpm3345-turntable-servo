/*
 * macros.h - Todas las macros
 *
 * El manejo de registros queda encerrado aca: en el resto del codigo no
 * aparece nunca un registro con desplazamientos de bits.
 * Prefijo M_, nombres por funcion. Se usan como sentencia: M_ENABLE_USART;
 *
 * Depende de main.h (pines): en cada .c se incluye primero main.h y despues macros.h
 */

#ifndef MACROS_H_
#define MACROS_H_

/* ---------- Puertos ---------- */

/* Esqueleto: solo lo que ya se usa. PD5 (DEBUG) y PC3 (SW_RPM) entrada con pull-up,
 * PB2 (FUSE), PD3 (HALL) y PD2 (OVRC) entrada sin pull-up (divisor externo / sensor / LM393), PD6 (PWMO),
 * PD4 (RELAY) y PC0 (PULSE) salida en bajo, PC5 (LERR) salida en alto (LED apagado), PD7 (LED_RPM) salida */
#define M_CONFIG_PORTS	do \
	{ \
		DEBUG_DDR &= ~(1 << DEBUG_BIT); \
		DEBUG_PORT |= (1 << DEBUG_BIT); \
		SW_RPM_DDR &= ~(1 << SW_RPM_BIT); \
		SW_RPM_PORT |= (1 << SW_RPM_BIT); \
		FUSE_DDR &= ~(1 << FUSE_BIT); \
		HALL_DDR &= ~(1 << HALL_BIT); \
		HALL_PORT &= ~(1 << HALL_BIT); \
		OVRC_DDR &= ~(1 << OVRC_BIT); \
		OVRC_PORT &= ~(1 << OVRC_BIT); \
		FUSE_PORT &= ~(1 << FUSE_BIT); \
		PWMO_PORT &= ~(1 << PWMO_BIT); \
		PWMO_DDR |= (1 << PWMO_BIT); \
		RELAY_PORT &= ~(1 << RELAY_BIT); \
		RELAY_DDR |= (1 << RELAY_BIT); \
		PULSE_PORT &= ~(1 << PULSE_BIT); \
		PULSE_DDR |= (1 << PULSE_BIT); \
		LERR_PORT |= (1 << LERR_BIT); \
		LERR_DDR |= (1 << LERR_BIT); \
		LED_RPM_DDR |= (1 << LED_RPM_BIT); \
	} while (0)

/* ---------- Fusible ---------- */

/* Vale 1 si FUSE esta en alto: fusible sano (filtrado por hardware) */
#define M_FUSE_OK	(FUSE_PIN & (1 << FUSE_BIT))

/* ---------- Sobrecorriente ---------- */

/* Vale 1 si OVRC esta en alto: sobrecorriente, enclavada por el LM393 hasta apagar */
#define M_OVRC_FAULT	(OVRC_PIN & (1 << OVRC_BIT))

/* ---------- LED de error ---------- */

/* El LED va a +5 V por R41: prende con LERR en bajo */
#define M_LERR_ON	(LERR_PORT &= ~(1 << LERR_BIT))
#define M_LERR_OFF	(LERR_PORT |= (1 << LERR_BIT))
/* ---------- Latido al watchdog analogico ---------- */

/* Conmuta PULSE. Solo lo toca el lazo: el read-modify-write no compite con ninguna ISR */
#define M_PULSE_TOGGLE	(PULSE_PORT ^= (1 << PULSE_BIT))

/* ---------- Interruptor 33/45 ---------- */

/* Vale 1 si el interruptor esta cerrado (PC3 a masa). El antirrebote es por hardware */
#define M_SW_RPM_CLOSED	(!(SW_RPM_PIN & (1 << SW_RPM_BIT)))

/* Velocidad que marca el interruptor: cerrado 33, abierto 45 */
#define M_SW_RPM_SPEED	((M_SW_RPM_CLOSED) ? 33 : 45)

/* LEDs de velocidad: 33 -> PD7 en 1, 45 -> PD7 en 0 */
#define M_LED_RPM(speed)	do \
	{ \
		if ((speed) == 33) \
		{ \
			LED_RPM_PORT |= (1 << LED_RPM_BIT); \
		} \
		else \
		{ \
			LED_RPM_PORT &= ~(1 << LED_RPM_BIT); \
		} \
	} while (0)

/* ---------- Rele ---------- */

#define M_RELAY_ALLOW	(RELAY_PORT |= (1 << RELAY_BIT))
#define M_RELAY_DENY	(RELAY_PORT &= ~(1 << RELAY_BIT))

/* ---------- Timer0: PWM del motor ---------- */

/* Fast PWM 8 bits (modo 3, TOP = 0xFF), duty 0, salida desconectada */
#define M_CONFIG_TIMER_0	do \
	{ \
		TCCR0A = (1 << WGM01) | (1 << WGM00); \
		OCR0A = 0; \
	} while (0)

/* Sin prescaler: 16 MHz / 256 = 62,5 kHz */
#define M_ENABLE_TIMER_0	(TCCR0B = (1 << CS00))

/* Ancho de pulso (OCR0A). Tiene doble buffer: se toma en el proximo TOP */
#define M_PWM_DUTY(duty)	(OCR0A = (duty))

/* Conecta OC0A al pin / lo desconecta: el pin queda con el valor de PORT (bajo) */
#define M_ENABLE_PWM_OUT	(TCCR0A |= (1 << COM0A1))
#define M_DISABLE_PWM_OUT	do \
	{ \
		TCCR0A &= ~((1 << COM0A1) | (1 << COM0A0)); \
		PWMO_PORT &= ~(1 << PWMO_BIT); \
	} while (0)

/* Interrupcion por desborde del Timer0 (ISR_pwm), una por ciclo del PWM */
#define M_ENABLE_PWM_INT	(TIMSK0 |= (1 << TOIE0))

/* ---------- Lazo de velocidad ---------- */

/* Vuelta en us de rpm en milesimas: 60.000.000.000 / rpm, que no entra en 32 bits. Se hace
 * en dos pasos: cociente y resto de 600.000.000 / rpm, x 100 */
#define M_RPM_TO_PERIOD(rpm)	((600000000UL / (uint32_t)(rpm)) * 100 + ((600000000UL % (uint32_t)(rpm)) * 100) / (uint32_t)(rpm))

/* Indice de cada velocidad en las tablas: 33 -> 0, 45 -> 1 */
#define M_SPEED_INDEX(speed)	(((speed) == 33) ? 0 : 1)

/* x recortado entre lo y hi */
#define M_CLAMP(x, lo, hi)	(((x) < (lo)) ? (lo) : (((x) > (hi)) ? (hi) : (x)))


/* ---------- Jumper de debug ---------- */

/* Vale 1 si el jumper esta puesto (cierra PD5 a masa) */
#define M_DEBUG_JUMPER	(!(DEBUG_PIN & (1 << DEBUG_BIT)))

/* ---------- USART ---------- */

/* Divisor del baud rate (BAUD_RATE en main.h) */
#define USART_UBRR	((F_CPU / (16UL * BAUD_RATE)) - 1)

/* 38400 baudios, 8 bits, sin paridad, 1 de stop (8N1) */
#define M_CONFIG_USART	do \
	{ \
		UBRR0 = USART_UBRR; \
		UCSR0A = 0; \
		UCSR0C = (1 << UCSZ01) | (1 << UCSZ00); \
	} while (0)

#define M_ENABLE_USART	(UCSR0B |= (1 << RXEN0) | (1 << TXEN0))
#define M_DISABLE_USART	(UCSR0B &= ~((1 << RXEN0) | (1 << TXEN0)))

/* Escribe un byte en el registro de envio */
#define M_USART_SEND(byte)	(UDR0 = (byte))

/* Lee el byte recibido */
#define M_USART_READ	(UDR0)

/* Vacia el receptor: lee y descarta mientras haya bytes sin leer */
#define M_USART_FLUSH	do \
	{ \
		while (UCSR0A & (1 << RXC0)) \
		{ \
			(void)UDR0; \
		} \
	} while (0)

/* Interrupcion por byte recibido */
#define M_ENABLE_RX_INT	(UCSR0B |= (1 << RXCIE0))
#define M_DISABLE_RX_INT	(UCSR0B &= ~(1 << RXCIE0))

/* Interrupcion por registro de envio vacio */
#define M_ENABLE_EMPTY_DATA_INT	(UCSR0B |= (1 << UDRIE0))
#define M_DISABLE_EMPTY_DATA_INT	(UCSR0B &= ~(1 << UDRIE0))

/* Interrupcion por transmision completa (salio el ultimo bit) */
#define M_ENABLE_TX_DONE_INT	(UCSR0B |= (1 << TXCIE0))
#define M_DISABLE_TX_DONE_INT	(UCSR0B &= ~(1 << TXCIE0))

/* ---------- Timer2: tick de 1 ms ---------- */

/* CTC hasta OCR2A = TICKS_PER_MS - 1 (249) e interrupcion por comparacion.
 * Con prescaler 64: 16 MHz / 64 = 250 kHz, un paso cada 4 us; 250 pasos = 1 ms */
#define M_CONFIG_TIMER_2	do \
	{ \
		TCCR2A = (1 << WGM21); \
		OCR2A = TICKS_PER_MS - 1; \
		TIMSK2 |= (1 << OCIE2A); \
	} while (0)

#define M_ENABLE_TIMER_2	(TCCR2B = (1 << CS22))
#define M_DISABLE_TIMER_2	(TCCR2B &= ~((1 << CS22) | (1 << CS21) | (1 << CS20)))

/* Cuenta del Timer2 (0 a TICKS_PER_MS - 1, pasos de 4 us) */
#define M_TIMER2_COUNT	(TCNT2)

/* Vale distinto de 0 si el Timer2 llego al tope y su ISR todavia no corrio */
#define M_TIMER2_PENDING	(TIFR2 & (1 << OCF2A))

/* ---------- Hall ---------- */

/* INT1: sensor Hall, pulso alto por iman. Flanco de subida; baja un flag viejo antes de habilitar */
#define M_CONFIG_HALL	do \
	{ \
		EICRA |= (1 << ISC11) | (1 << ISC10); \
		EIFR = (1 << INTF1); \
	} while (0)

#define M_ENABLE_HALL	(EIMSK |= (1 << INT1))
#define M_DISABLE_HALL	(EIMSK &= ~(1 << INT1))

/* ---------- Nombres de las rutinas de interrupcion ---------- */

/* A la derecha, el nombre que define avr-libc para el casillero de cada rutina en la tabla
 * de interrupciones (ej. USART_TX_vect = __vector_20). Se usa ese y no el numero porque
 * avr-libc ya trae el casillero correcto para el micro con que se compila */
#define ISR_empty_data	USART_UDRE_vect	/* USART: registro de envio vacio */
#define ISR_tx_done	USART_TX_vect	/* USART: transmision completa */
#define ISR_rx	USART_RX_vect	/* USART: byte recibido */
#define ISR_tick	TIMER2_COMPA_vect	/* Timer2: tick de 1 ms */
#define ISR_hall	INT1_vect	/* INT1: paso un iman */
#define ISR_pwm	TIMER0_OVF_vect	/* Timer0: desborde, un ciclo del PWM */

#endif	/* MACROS_H_ */
