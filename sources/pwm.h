/*
 * pwm.h - El PWM del motor
 */

#ifndef PWM_H_
#define PWM_H_

extern uint16_t G_PWM_DUTY;	/* duty que esta saliendo, 8.8, para el TLM */

void f_pwm_init(void);
void f_pwm_set_duty(uint16_t duty);
void f_pwm_start(void);
void f_pwm_stop(void);

#endif	/* PWM_H_ */
