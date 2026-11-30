/*
 * eMMC partition table (platform/msm_shared/partition_parser.c): MBR/EBR and
 * GPT header + entry-array parsing through partition_read_table(), followed by
 * the lookups aboot/lk2nd make. The input is the disk: mmc_read() serves it.
 *
 * The parser keeps its table in file-scope statics with no reset API, so this
 * harness includes the upstream source unmodified and clears that state before
 * each input (each input's result depends only on that input).
 */
#include "../../platform/msm_shared/partition_parser.c"

static const uint8_t *disk;
static size_t disk_size;

uint32_t mmc_get_device_blocksize(void) { return 512; }
uint64_t mmc_get_device_capacity(void) { return disk_size; }
uint32_t mmc_read(uint64_t data_addr, uint32_t *out, uint32_t data_len)
{
	if (data_addr > disk_size || data_len > disk_size - data_addr)
		return 1;	/* read past the end of the card fails, like the MMC driver */
	memcpy(out, disk + data_addr, data_len);
	return 0;
}
uint32_t mmc_write(uint64_t a, uint32_t l, void *in) { (void)a; (void)l; (void)in; return 1; }
uint32_t mmc_erase_card(uint64_t a, uint64_t l) { (void)a; (void)l; return 1; }
/* A/B slot scanning (ab_partition_parser.c) is a separate consumer of the table:
 * report a single-slot device. */
bool partition_scan_for_multislot(void) { return false; }
bool _partition_multislot_is_supported(void) { return false; }

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 512 || size > (8 << 20))
		return -1;
	disk = data;
	disk_size = size & ~(size_t)511;

	free(partition_entries);
	partition_entries = NULL;
	partition_count = 0;
	gpt_partitions_exist = 0;
	parse_secondary_gpt = 0;
	flashing_gpt = 0;
	/* mmc_boot_read_gpt() frees new_buffer without clearing it; it is not ours to free */
	new_buffer = NULL;

	if (partition_read_table() == 0) {
		partition_dump();
		const char *names[] = { "boot", "aboot", "dtbo", "splash", "userdata", "recovery" };
		for (unsigned i = 0; i < sizeof(names) / sizeof(names[0]); i++) {
			int idx = partition_get_index(names[i]);
			if (idx >= 0) {
				partition_get_size(idx);
				partition_get_offset(idx);
				partition_get_lun(idx);
			}
		}
	}
	return 0;
}
