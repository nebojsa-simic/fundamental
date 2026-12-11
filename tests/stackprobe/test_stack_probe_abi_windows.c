// Windows-only direct ABI test for the ___chkstk_ms helper.
//
// The compiler calls this helper with the requested frame size in RAX, before
// it executes `sub %rax, %rsp`. A C call would pass the size in RCX, so the
// probe is invoked from inline asm that also plants sentinels in RCX and RBX
// to prove they survive.

#include <stddef.h>
#include <stdint.h>

#include "test_stack_probe_abi.h"

#define RCX_MARK 0x1122334455667788
#define RBX_MARK 0x8877665544332211

/* Stringify the marks so the asm immediates cannot drift from the C values. */
#define STR_INNER(x) #x
#define STR(x) STR_INNER(x)

__attribute__((noinline)) static int probe_call(uint64_t size)
{
	uint64_t rax_out;
	uint64_t rcx_out;
	uint64_t rbx_out;

	__asm__ __volatile__(
		"movq %[size], %%rax\n\t"
		"movabsq $" STR(RCX_MARK) ", %%rcx\n\t"
								  "movabsq $" STR(
									  RBX_MARK) ", %%rbx\n\t"
												"call ___chkstk_ms\n\t"
												"movq %%rax, %[ra]\n\t"
												"movq %%rcx, %[rc]\n\t"
												"movq %%rbx, %[rb]\n\t"
		: [ra] "=&r"(rax_out), [rc] "=&r"(rcx_out), [rb] "=&r"(rbx_out)
		: [size] "r"(size)
		: "rax", "rcx", "rbx", "memory");

	return rax_out == size && rcx_out == (uint64_t)RCX_MARK &&
		   rbx_out == (uint64_t)RBX_MARK;
}

int fun_test_stack_probe_abi(void)
{
	static const uint64_t sizes[] = { 0,	  1,	  0xfff, 0x1000,
									  0x1001, 0x2fff, 0x3000 };
	size_t i;

	for (i = 0; i < sizeof sizes / sizeof sizes[0]; i++) {
		if (!probe_call(sizes[i]))
			return 0;
	}

	return 1;
}