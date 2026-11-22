/* Windows 3.1 is all 16-bit: native32's 32-bit dispatch is empty. */
#include "recomp_types.h"
static void none(void) {}
const recomp_dispatch_entry_t recomp_dispatch_table[1] = { { 0xFFFFFFFFu, none } };
const uint32_t recomp_dispatch_count = 0;
