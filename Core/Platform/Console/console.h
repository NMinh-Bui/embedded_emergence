#ifndef CONSOLE_H
#define CONSOLE_H

/* Set up USART2 and arm its receive interrupt. */
void Console_Init(void);
/* Read one byte from the receive buffer. */
bool Console_Read(uint8_t *byte);
/* Consume the receive fault flag and clear invalid data. */
bool Console_TakeRxFault(void);
/* Queue a complete byte span when enough TX buffer space is available. */
bool Console_Queue(const uint8_t *data, size_t size);
/* Return space available in the transmit queue. */
size_t Console_TxAvailable(void);
/* Start or retire an interrupt-driven chunk of UART data. */
void Console_Flush(void);

#endif
