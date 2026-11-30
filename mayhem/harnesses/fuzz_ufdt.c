/*
 * DTBO overlay application (lib/libufdt), as lk2nd does for the dtbo partition
 * and extlinux "fdtoverlays". Input: [u32 LE main-size][main fdt][overlay fdt].
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>
#include <ufdt_overlay.h>
#include <libufdt_sysdeps.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 4)
		return -1;
	uint32_t msz = data[0] | data[1] << 8 | data[2] << 16 | (uint32_t)data[3] << 24;
	data += 4; size -= 4;
	if (msz > size)
		return -1;
	size_t osz = size - msz;
	void *main_fdt = malloc(msz ? msz : 1);
	void *ov = malloc(osz ? osz : 1);
	memcpy(main_fdt, data, msz);
	memcpy(ov, data + msz, osz);

	/* dev_tree.c get_board_dtb() only hands a DTBO entry to ufdt_apply_overlay()
	 * after fdt_check_header() accepts it (its fdt_check_header_ext() only adds
	 * 32-bit address-overflow checks that cannot fail for a heap copy) */
	int ov_ok = osz >= sizeof(struct fdt_header) && fdt_check_header(ov) == 0;
	struct fdt_header *m = ov_ok ? ufdt_install_blob(main_fdt, msz) : NULL;
	if (m) {
		struct fdt_header *res = ufdt_apply_overlay(m, msz, ov, osz);
		if (res)
			dto_free(res);
	}
	free(main_fdt);
	free(ov);
	return 0;
}
