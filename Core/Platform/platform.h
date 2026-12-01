#ifndef PLATFORM_H
#define PLATFORM_H

/* Set up the board and register its motor shutdown callback. */
void Platform_Init(void (*stop_outputs)(void));
/* Start FreeRTOS after all project tasks have been created. */
void Platform_StartScheduler(void);
/* Reload the hardware watchdog. */
void Platform_RefreshWatchdog(void);
/* Return the current time in milliseconds. */
uint32_t Platform_Now(void);
/* Stop motor outputs and halt execution on a fatal error. */
void Error_Handler(void);

#endif
