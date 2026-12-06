/*
 * isrs.h - Datos que las ISR comparten con el resto
 */

#ifndef ISRS_H_
#define ISRS_H_

extern volatile uint32_t G_MS_TICKS_ISR;	/* ms desde el arranque, lo escribe ISR_tick */
extern volatile uint32_t G_HALL_STAMP_ISR;	/* momento del ultimo pulso, unidades de 4 us */
extern volatile uint8_t G_HALL_NEW_ISR;	/* 1 = pulso nuevo: lo sube ISR_hall, lo baja el lazo */
extern volatile uint8_t G_PWM_INT_ISR;	/* parte entera del duty (8.8), la lee ISR_pwm */
extern volatile uint8_t G_PWM_FRAC_ISR;	/* fraccion del duty en 1/256, la lee ISR_pwm */

#endif	/* ISRS_H_ */
