#ifndef DRYRUN_H
#define DRYRUN_H

/* Create the application task for USB-only motor tests. */
void Dryrun_CreateTask(unsigned priority, uint32_t period_ms);

#endif
