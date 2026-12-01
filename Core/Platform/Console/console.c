#include "library.h"

#define RX_CAPACITY 256U
#define TX_CAPACITY 1024U
#define TX_CHUNK 96U

UART_HandleTypeDef huart2;
static uint8_t rx_byte;
static uint8_t rx_data[RX_CAPACITY];
static volatile unsigned rx_write, rx_read;
static volatile bool rx_fault;

/* The application task owns both TX indices. */
static uint8_t tx_data[TX_CAPACITY];
static unsigned tx_write, tx_read;
static unsigned tx_in_flight;
static volatile bool tx_complete;

/* Configure the ST-LINK virtual COM port and start interrupt-driven receive. */
void Console_Init(void) {
    __HAL_RCC_GPIOA_CLK_ENABLE();
    GPIO_InitTypeDef gpio = {0};
    gpio.Pin = GPIO_PIN_2 | GPIO_PIN_3;
    gpio.Mode = GPIO_MODE_AF_PP;
    gpio.Pull = GPIO_NOPULL;
    gpio.Speed = GPIO_SPEED_FREQ_HIGH;
    gpio.Alternate = GPIO_AF7_USART2;
    HAL_GPIO_Init(GPIOA, &gpio);

    __HAL_RCC_USART2_CLK_ENABLE();
    huart2.Instance = USART2;
    huart2.Init.BaudRate = 115200;
    huart2.Init.WordLength = UART_WORDLENGTH_8B;
    huart2.Init.StopBits = UART_STOPBITS_1;
    huart2.Init.Parity = UART_PARITY_NONE;
    huart2.Init.Mode = UART_MODE_TX_RX;
    huart2.Init.HwFlowCtl = UART_HWCONTROL_NONE;
    huart2.Init.OverSampling = UART_OVERSAMPLING_16;
    if (HAL_UART_Init(&huart2) != HAL_OK ||
        HAL_UART_Receive_IT(&huart2, &rx_byte, 1) != HAL_OK) {
        Error_Handler();
    }
    /* The UART interrupt updates buffers and flags without calling the kernel. */
    HAL_NVIC_SetPriority(USART2_IRQn, 2, 0);
    HAL_NVIC_EnableIRQ(USART2_IRQn);
}

/* Pass USART2 interrupts to the HAL UART handler. */
void USART2_IRQHandler(void) {
    HAL_UART_IRQHandler(&huart2);
}

/* Store the received byte in the RX ring and rearm the interrupt. */
void HAL_UART_RxCpltCallback(UART_HandleTypeDef *uart) {
    if (uart->Instance != USART2) {
        return;
    }
    unsigned next = (rx_write + 1U) % RX_CAPACITY;
    if (next == rx_read) {
        rx_fault = true;
    } else {
        rx_data[rx_write] = rx_byte;
        __DMB();
        rx_write = next;
    }
    if (HAL_UART_Receive_IT(uart, &rx_byte, 1) != HAL_OK) {
        rx_fault = true;
    }
}

/* Latch a USART2 receive fault and restart reception. */
void HAL_UART_ErrorCallback(UART_HandleTypeDef *uart) {
    if (uart->Instance != USART2) {
        return;
    }
    rx_fault = true;
    HAL_UART_AbortReceive(uart);
    HAL_UART_Receive_IT(uart, &rx_byte, 1);
}

/* Signal that the application can reclaim the transmitted buffer span. */
void HAL_UART_TxCpltCallback(UART_HandleTypeDef *uart) {
    if (uart->Instance == USART2) {
        tx_complete = true;
    }
}

/* Consume a receive fault and discard the affected RX bytes atomically. */
bool Console_TakeRxFault(void) {
    uint32_t primask = __get_PRIMASK();
    __disable_irq();
    bool fault = rx_fault;
    if (fault) {
        rx_read = rx_write;
        rx_fault = false;
    }
    __set_PRIMASK(primask);
    return fault;
}

/* Return the next buffered RX byte when available. */
bool Console_Read(uint8_t *byte) {
    unsigned index = rx_read;
    if (index == rx_write) {
        return false;
    }
    __DMB();
    *byte = rx_data[index];
    __DMB();
    rx_read = (index + 1U) % RX_CAPACITY;
    return true;
}

/* Reclaim a span after the UART has finished transmitting it. */
static void Console_RetireTx(void) {
    if (tx_in_flight && tx_complete) {
        tx_read = (tx_read + tx_in_flight) % TX_CAPACITY;
        tx_in_flight = 0;
    }
}

/* Check the TX queue capacity after reclaiming completed bytes. */
size_t Console_TxAvailable(void) {
    Console_RetireTx();
    unsigned used = (tx_write + TX_CAPACITY - tx_read) % TX_CAPACITY;
    return TX_CAPACITY - 1U - used;
}

/* Append a complete frame, including any zero bytes. */
bool Console_Queue(const uint8_t *data, size_t size) {
    if (size > Console_TxAvailable()) {
        return false;
    }
    for (size_t i = 0; i < size; ++i) {
        tx_data[tx_write] = data[i];
        tx_write = (tx_write + 1U) % TX_CAPACITY;
    }
    return true;
}

/* Send one bounded, contiguous chunk without blocking the application task. */
void Console_Flush(void) {
    Console_RetireTx();
    if (tx_in_flight) {
        return;
    }
    unsigned available = tx_write >= tx_read ? tx_write - tx_read : TX_CAPACITY - tx_read;
    unsigned size = available < TX_CHUNK ? available : TX_CHUNK;
    if (size) {
        tx_complete = false;
        if (HAL_UART_Transmit_IT(&huart2, &tx_data[tx_read], (uint16_t)size) == HAL_OK) {
            tx_in_flight = size;
        }
    }
}
