#ifndef MOTOR_SIMULATOR_H
#define MOTOR_SIMULATOR_H

#if APP_DRY_RUN
/* Set the fixed geometry of a virtual motor before its control worker starts. */
void MotorSim_Configure(MotorId motor, uint16_t counts_per_rev, int polarity);
/* Apply the requested PWM compare value to the virtual motor. */
void MotorSim_SetPwm(MotorId motor, uint32_t compare);
/* Apply the requested direction to the virtual motor. */
void MotorSim_SetDirection(MotorId motor, int direction);
/* Read the simulated raw quadrature count as an unsigned rolling counter. */
uint32_t MotorSim_ReadCount(MotorId motor);
#endif

#endif
