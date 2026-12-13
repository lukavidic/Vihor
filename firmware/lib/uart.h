/*
 * uart.h - UART1 i UART2 sa kruznim baferima (prijem i slanje u prekidu)
 *
 * Nijedna funkcija ne ceka: uart_getc() vraca -1 ako nema znaka,
 * uart_putc() vraca false ako je bafer za slanje pun (znak se odbacuje).
 */
#ifndef UART_H
#define UART_H

#include <stdint.h>
#include <stdbool.h>

#define UART_RX_SIZE 128     /* velicine moraju biti stepen broja 2 */
#define UART_TX_SIZE 256

void     uart_init(uint8_t id, uint32_t baud);      /* id: 1 ili 2 */
int16_t  uart_getc(uint8_t id);                     /* -1 = nema primljenog znaka */
uint16_t uart_rx_count(uint8_t id);                 /* broj znakova u baferu za prijem */
uint16_t uart_rx_overflows(uint8_t id);             /* koliko je znakova izgubljeno */
bool     uart_putc(uint8_t id, char c);
uint16_t uart_puts(uint8_t id, const char *s);      /* vraca broj poslanih znakova */
void     uart_put_u32(uint8_t id, uint32_t v);      /* broj, decimalno */
void     uart_put_i32(uint8_t id, int32_t v);
void     uart_put_hex8(uint8_t id, uint8_t v);      /* npr. 0x70 -> "70" */
bool     uart_tx_idle(uint8_t id);                  /* sve poslano */

#endif
