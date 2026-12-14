#ifndef FUNCTIONS_H
#define FUNCTIONS_H

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <nrfx_uarte.h>

/* Pinnar */
#define PIN_TXD_0 20   /* UARTE0 -> PC (virtuell COM-port via USB)   */
#define PIN_RXD_0 22
#define PIN_TXD_1 36   /* UARTE1 -> Raspberry Pi 5 (P1.04 = 32 + 4)  */
#define PIN_RXD_1 37   /* P1.05 = 32 + 5                             */

#define MAX_STRING_LENGTH 128
#define BUF_SIZE          64     /* ringbuffer, MASTE vara 2-potens */

/* Instanserna definieras i main.c */
extern nrfx_uarte_t instance_0;
extern nrfx_uarte_t instance_1;

static uint8_t rxByte0;
static uint8_t rxByte1;

static bool rx0Ready = false;  /* flagga for main() att ett tecken kommit in */
static bool rx1Ready = false;  /* flagga for main() att ett tecken kommit in */

void uart_init(void);

/* Blockerande sändning (anropas ALDRIG från interrupt) */
void uart_send(nrfx_uarte_t *inst, const char *str);
void uart_send_line(nrfx_uarte_t *inst, const char *str);   /* lägger på "\r\n" */

/* Hämta ett mottaget tecken ur ringbufferten. true om ett tecken fanns. */
bool uart0_get_byte(uint8_t *out);
bool uart1_get_byte(uint8_t *out);

// void uarte_handler_0(nrfx_uarte_event_t const *p_event, void *p_context);
// void uarte_handler_1(nrfx_uarte_event_t const *p_event, void *p_context);

void uart_bb_tx(uint32_t pin, uint8_t data, float baudrate);
void uart_bb_send(uint32_t pin, const char *str, float baudrate);

#endif
