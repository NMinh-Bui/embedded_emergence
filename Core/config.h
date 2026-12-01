#ifndef CONFIG_H
#define CONFIG_H

/* Set to 1 for USB-only tests or 0 to drive the motor outputs. */
#define APP_DRY_RUN 1

#if APP_DRY_RUN != 0 && APP_DRY_RUN != 1
#error APP_DRY_RUN must be 0 or 1
#endif

/* Larger FreeRTOS priority numbers run before smaller ones. */
#define MOTOR_WORKER_PRIORITY      2U
#define DRYRUN_TASK_PRIORITY       1U
#define DEMO_CONTROL_TASK_PRIORITY 1U

/* FreeRTOS stack sizes are measured in StackType_t words. */
#define MOTOR_WORKER_STACK_WORDS   256U
#define APPLICATION_STACK_WORDS    1024U

#define MOTOR_WORKER_PERIOD_MS     20U
#define MOTOR_SAMPLE_PERIOD_MS     100U
#define MOTOR_WORKER_STALE_MS      150U
#define APPLICATION_PERIOD_MS      5U
#define MOTOR_TELEMETRY_PERIOD_MS   2000U

#endif
