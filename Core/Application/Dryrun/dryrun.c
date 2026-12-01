#include "library.h"

/* Run the shared application service in the dry-run task. */
void Dryrun_CreateTask(unsigned priority, uint32_t period_ms) {
    App_CreateServiceTask("Dryrun", priority, period_ms);
}
