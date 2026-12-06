/*
 * control.h - El lazo de velocidad
 */

#ifndef CONTROL_H_
#define CONTROL_H_

extern uint8_t G_STATE;	/* estado del equipo: ST_STARTUP, ST_RUN, ST_STOP, ST_FAULT */
extern uint8_t G_SPEED_NOW;	/* velocidad de ahora, 33 o 45 (al encender = START_SPD) */
extern uint8_t G_FAULT_CODE;	/* codigo de la falla; 0 = ninguna */
extern uint8_t G_FAULT_FLT_NEW;	/* 1 = hay que mandar el FLT de G_FAULT_CODE (lo baja f_serial_telemetry) */
extern uint32_t G_HALL_PERIOD;	/* vuelta completa desde el ultimo iman, en us */
extern uint32_t G_HALL_SEGMENT;	/* tramo desde el iman anterior, en us */
extern uint8_t G_HALL_MAGNET;	/* numero de iman del ultimo periodo */
extern uint8_t G_HALL_PERIOD_NEW;	/* 1 = hay un periodo para el TLM (lo baja f_serial_telemetry) */
extern int32_t G_CTRL_MEASURE;	/* vuelta para el PI, us: iman a iman con huella, o la vuelta entera */
extern uint8_t G_OVER_ALERT;	/* 1 = alerta de sobrevelocidad, para el TLM */
extern uint8_t G_FP_STATE;	/* huella: FP_NONE, FP_CAL, FP_ID, FP_LOCKED */
extern int32_t G_CTRL_FF[2];	/* duty de partida aprendido de 33 y 45, 16.16; 0 = el de la EEPROM */

void f_control_apply(void);
void f_control_start(void);
void f_control_standby(void);
void f_control_speed(void);
void f_control_switch(void);
void f_control_heartbeat(void);
void f_control_period(void);
void f_control_update(void);
void f_control_calibrate(void);
void f_control_faults(void);
void f_control_led(void);
void f_control_fuse(void);
void f_control_overcurrent(void);
void f_control_fault(uint8_t code);
void f_rele_onoff(uint8_t mode, uint8_t origin);

#endif	/* CONTROL_H_ */
