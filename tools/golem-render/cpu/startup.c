/* minimal Cortex-M7 start for QEMU: vector table, FPU on, SysTick counter, then newlib's _start */
#include <stdint.h>
extern void _start(void);
extern uint32_t __stack;
volatile uint32_t cpu_tickOverflows;
void SysTick_Handler(void) { cpu_tickOverflows++; }
static void hang(void) { for(;;); }
__attribute__((naked, noreturn)) void reset_handler(void)
{
	__asm volatile(
		"ldr r0, =0xE000ED88\n"		/* CPACR: CP10, CP11 full access */
		"ldr r1, [r0]\n"
		"orr r1, r1, #(0xF << 20)\n"
		"str r1, [r0]\n"
		"dsb\n isb\n"
		"b _start\n");
}
__attribute__((section(".vectors"), used)) const void* vectors[16] = {
	&__stack, (void*)reset_handler, (void*)hang, (void*)hang, (void*)hang, (void*)hang, (void*)hang, 0, 0, 0, 0,
	(void*)hang, (void*)hang, 0, (void*)hang, (void*)SysTick_Handler };
