/* The ST reset handler calls __libc_init_array. GNU -nostartfiles omits the
 * generic crt0, so provide its empty C initialization/finalization hooks. */
void _init(void) { }
void _fini(void) { }
