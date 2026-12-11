#ifndef FUNDAMENTAL_TEST_STACK_PROBE_ABI_H
#define FUNDAMENTAL_TEST_STACK_PROBE_ABI_H

/* Direct ABI check for the Windows ___chkstk_ms helper. Implemented only by
 * the Windows build unit; the portable test calls it when the build script
 * enables FUNDAMENTAL_TEST_STACK_PROBE_ABI. */
int fun_test_stack_probe_abi(void);

#endif /* FUNDAMENTAL_TEST_STACK_PROBE_ABI_H */