# FreeRTOS Kernel V11.2.0

The sources are an unmodified subset of
[FreeRTOS-Kernel V11.2.0](https://github.com/FreeRTOS/FreeRTOS-Kernel/tree/V11.2.0)
at commit `0adc196d4bd52a2d91102b525b0aafc1e14a2386`. The subset contains
the kernel scheduler, lists, queues and mutexes, public headers, and the
GCC ARM Cortex-M4F port. See [LICENSE.md](LICENSE.md).

Project settings are in `Core/Platform/FreeRTOSConfig.h`. Task stacks and the
controller mutex use static allocation.
