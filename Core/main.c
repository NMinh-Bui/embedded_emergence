#include "library.h"

/* Initialize the board and create all project tasks before scheduling begins. */
int main(void) {
    Platform_Init(Motor_OutputsOff);
    Motor_Init();
    App_Init();

    /* Each motor has one periodic worker with MOTOR_WORKER_STACK_WORDS. */
    Motor_CreateWorker(MOTOR_M1, "Motor1", MOTOR_WORKER_PRIORITY, MOTOR_WORKER_PERIOD_MS, App_RunMotorCycle);
    Motor_CreateWorker(MOTOR_M2, "Motor2", MOTOR_WORKER_PRIORITY, MOTOR_WORKER_PERIOD_MS, App_RunMotorCycle);
    Motor_CreateWorker(MOTOR_M3, "Motor3", MOTOR_WORKER_PRIORITY, MOTOR_WORKER_PERIOD_MS, App_RunMotorCycle);
    Motor_CreateWorker(MOTOR_M4, "Motor4", MOTOR_WORKER_PRIORITY, MOTOR_WORKER_PERIOD_MS, App_RunMotorCycle);
    Motor_CreateWorker(MOTOR_M5, "Motor5", MOTOR_WORKER_PRIORITY, MOTOR_WORKER_PERIOD_MS, App_RunMotorCycle);
    Motor_CreateWorker(MOTOR_M6, "Motor6", MOTOR_WORKER_PRIORITY, MOTOR_WORKER_PERIOD_MS, App_RunMotorCycle);

    /* The selected application task uses APPLICATION_STACK_WORDS. */
#if APP_DRY_RUN
    Dryrun_CreateTask(DRYRUN_TASK_PRIORITY, APPLICATION_PERIOD_MS);
#else
    Democontrol_CreateTask(DEMO_CONTROL_TASK_PRIORITY, APPLICATION_PERIOD_MS);
#endif

    Platform_StartScheduler();
}
