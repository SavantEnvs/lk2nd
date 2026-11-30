/*
 * QCDT device tree table (the boot image "dt" section): dev_tree_validate +
 * dev_tree_get_entry_info from platform/msm_shared/dev_tree.c, called the way
 * aboot.c boot_linux_from_mmc() does, with a 2048-byte page size; the
 * selected entry is then bounds-checked and its DTB header validated as
 * aboot/update_device_tree() do next. fdt_check_header() reads a whole
 * struct fdt_header (libfdt's contract), hence the minimum entry size.
 * Built -m32 like the bootloader (pointers stored in uint32_t).
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <dev_tree.h>
#include <libfdt.h>

int fdt_check_header_ext(const void *fdt);	/* dev_tree.c, no header prototype */

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < sizeof(struct dt_table) || size > (8 << 20))
		return -1;
	/* aboot reads the dt section in whole pages, so the table sits in a
	 * page-rounded, zero-padded buffer */
	size_t padded = (size + 2047) & ~(size_t)2047;
	struct dt_table *table = calloc(1, padded);
	memcpy(table, data, size);
	uint32_t hdr_size = 0;
	struct dt_entry entry;

	/* aboot.c: validate, then reject a table larger than ROUND_TO_PAGE(dt_size) */
	if (dev_tree_validate(table, 2048, &hdr_size) == 0 && hdr_size <= padded &&
	    dev_tree_get_entry_info(table, &entry) == 0 &&
	    /* aboot.c: the selected entry must lie inside the dt section */
	    entry.offset <= UINT32_MAX - entry.size &&
	    entry.offset + entry.size <= size &&
	    entry.size >= sizeof(struct fdt_header)) {
		/* aboot copies the selected DTB out and update_device_tree() first
		 * validates its header the same way */
		void *dtb = malloc(entry.size);
		memcpy(dtb, (uint8_t *)table + entry.offset, entry.size);
		(void)(fdt_check_header(dtb) || fdt_check_header_ext(dtb));
		free(dtb);
	}
	free(table);
	return 0;
}
