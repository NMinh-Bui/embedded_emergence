#ifndef LIBRARY_H
#define LIBRARY_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#include <math.h>
#include <stdlib.h>

#include "config.h"
#include "stm32f4xx_hal.h"
#include "FreeRTOS.h"
#include "task.h"
#include "semphr.h"
#include "protocols/Messages/motor_messages.h"

/* Load the shared types before the headers that declare APIs using them. */
#include "Devices/Motor/motor.h"
#include "Devices/Motor/motor_simulator.h"
#include "Platform/Console/console.h"
#include "Platform/platform.h"
#include "Application/app.h"
#include "Application/Democontrol/democontrol.h"
#include "Application/Dryrun/dryrun.h"

#endif
