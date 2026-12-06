/*
 * serial.h - Capa de comunicacion
 *
 * Depende de main.h (COMM_BUFFER_SIZE): en cada .c se incluye primero main.h
 */

#ifndef SERIAL_H_
#define SERIAL_H_

/* Buffer unico para RX y TX: el protocolo es por turnos */
extern volatile uint8_t G_COMM_BUFFER_ISR[COMM_BUFFER_SIZE];
extern volatile uint8_t G_COMM_INDEX_ISR;	/* RX: proxima posicion libre; TX: proximo byte a transmitir */
extern volatile uint8_t G_COMM_LENGTH_ISR;	/* TX: largo del frame cargado */
extern volatile uint8_t G_COMM_STATE_ISR;	/* Semaforo: COMM_IDLE / ON_TX / ON_RX / ON_FRAME / READY */
extern volatile uint32_t G_COMM_RX_STAMP_ISR;	/* ms del ultimo byte recibido, lo escribe ISR_rx */

void f_serial_init(void);
void f_serial_send_ack(void);
void f_serial_send_nak(void);
void f_serial_send_err(uint8_t res);
void f_serial_start_tx(uint8_t length);
void f_serial_send(uint8_t cmd, uint8_t *data, uint8_t length);
void f_serial_rx_timeout(void);
void f_serial_wait_for(void);
void f_serial_stop_wait(void);
void f_serial_telemetry(void);
uint8_t f_serial_get_command(void);
void f_serial_process_cmd(uint8_t cmd);

#endif	/* SERIAL_H_ */
