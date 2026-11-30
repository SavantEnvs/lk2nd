/*
 * Board identity for dev_tree.c: fixed msm8916 values (an MSM8916 MTP, PM8916),
 * plus the storage hooks the DTBO path calls (no dtbo partition on the host).
 */
#include <stdint.h>
#include <stddef.h>
#include <string.h>

uint32_t board_platform_id(void) { return 206; }      /* MSM8916 */
uint32_t board_hardware_id(void) { return 8; }        /* MTP */
uint32_t board_hardware_subtype(void) { return 0; }
uint32_t board_soc_version(void) { return 0x10000; }
uint32_t board_target_id(void) { return 0x8; }
uint32_t board_foundry_id(void) { return 0; }
uint32_t board_pmic_target(uint8_t num) { return num == 0 ? 0x1000b : 0; }
uint32_t target_get_hlos_subtype(void) { return 0; }
uint32_t target_get_max_flash_size(void) { return 0x8000000; }
static uint8_t scratch[16];
void *target_get_scratch_address(void) { return scratch; }
uint32_t target_dev_tree_mem(void *fdt, uint32_t off) { (void)fdt; (void)off; return 0; }
int check_aboot_addr_range_overlap(uintptr_t start, uint32_t size) { (void)start; (void)size; return 0; }
int check_ddr_addr_range_bound(uintptr_t start, uint32_t size) { (void)start; (void)size; return 0; }
int target_is_emmc_boot(void) { return 1; }

/* No dtbo/recovery partitions on the host: the DTBO path finds none and falls back. */
int partition_get_index(const char *name) { (void)name; return -1; }
unsigned long long partition_get_size(int index) { (void)index; return 0; }
unsigned long long partition_get_offset(int index) { (void)index; return 0; }
uint8_t partition_get_lun(int index) { (void)index; return 0; }
void mmc_set_lun(uint8_t lun) { (void)lun; }
uint32_t mmc_page_size(void) { return 2048; }
uint32_t mmc_read(uint64_t off, uint32_t *out, uint32_t len) { (void)off; (void)out; (void)len; return 1; }
void get_recovery_dtbo_info(uint32_t *sz, void **buf) { *sz = 0; *buf = NULL; }
uint32_t smem_get_ram_ptable_version(void) { return 1; }

/* Empty dt_update_handler section (the firmware linker script defines these bounds). */
__asm__(".pushsection .rodata\n.globl __dt_update_start\n.globl __dt_update_end\n"
	"__dt_update_start:\n__dt_update_end:\n.long 0\n.popsection\n");
