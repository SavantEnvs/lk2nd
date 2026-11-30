/*
 * Device trees appended to a kernel image (platform/msm_shared/dev_tree.c,
 * dev_tree_appended), as aboot does for an Android boot image. The input is
 * the kernel image; the DTB offset comes from the zImage header word at
 * DTB_OFFSET (dtb_offset = 0), exactly like aboot without a header v2 dtb.
 * Built -m32: LK stores pointers in uint32_t fields (dt_entry.offset).
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <dev_tree.h>

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* aboot only calls this on a kernel image of at least the zImage header */
	if (size < 0x40 || size > (8 << 20))
		return -1;
	void *kernel = malloc(size);
	memcpy(kernel, data, size);
	/* the tags region receives the chosen DTB, which is bounded by the kernel image */
	void *tags = malloc(size);
	dev_tree_appended(kernel, size, 0, tags);
	free(tags);
	free(kernel);
	return 0;
}
