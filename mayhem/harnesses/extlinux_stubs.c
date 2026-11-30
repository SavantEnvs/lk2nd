/*
 * Link-time stand-ins for the boot hand-off that extlinux.c references but this
 * target never reaches (the fuzzed filesystem only holds extlinux.conf, so
 * expand_conf() fails before lk2nd_boot_label() loads anything).
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

const char *const *lk2nd_device_get_dtb_hints(void) { return NULL; }
void boot_linux(void *kernel, unsigned *tags, const char *cmdline, unsigned machtype,
		void *ramdisk, unsigned ramdisk_size, int boot_type) { abort(); }
static uint8_t scratch[16];
void *target_get_scratch_address(void) { return scratch; }
unsigned target_get_max_flash_size(void) { return sizeof(scratch); }
uint32_t get_ddr_start(void) { return 0x80000000u; }
unsigned board_machtype(void) { return 0; }
void arch_clean_invalidate_cache_range(uintptr_t start, size_t len) { (void)start; (void)len; }
/* fs.c's fs_init() registers ext2; this target registers its own fs instead and never calls it. */
void ext2_init(void) { }
