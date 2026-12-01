#ifndef APP_H
#define APP_H

/* Initialize the shared motor control state before any workers run. */
void App_Init(void);
/* Read feedback and update control output for one motor. */
void App_RunMotorCycle(MotorId motor);
/* Create the single service task used by the selected application mode. */
void App_CreateServiceTask(const char *name, unsigned priority, uint32_t period_ms);

#endif
