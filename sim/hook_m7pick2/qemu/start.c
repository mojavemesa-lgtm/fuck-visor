/* minimal Cortex-M7 vector table for qemu mps2-an500; newlib rdimon crt0 (_start) does the rest (semihosting) */
extern void _start(void);
extern unsigned long _stack_top;
void Reset_Handler(void) { _start(); for (;;) { } }
static void fault(void) { for (;;) { } }
__attribute__((section(".vectors"), used)) void *const vectors[16] = {
    &_stack_top, (void *)Reset_Handler, (void *)fault, (void *)fault, (void *)fault, (void *)fault, (void *)fault,
    0, 0, 0, 0, (void *)fault, (void *)fault, 0, (void *)fault, (void *)fault };
