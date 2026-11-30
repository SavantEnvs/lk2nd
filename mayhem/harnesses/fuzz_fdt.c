/*
 * Bundled libfdt (lib/libfdt): header check, read-only walk, then
 * open_into + overlay apply. Input: [u32 LE base-size][base fdt][overlay fdt].
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <libfdt.h>

static void walk(const void *fdt)
{
	int depth = 0, off = 0;
	for (int n = 0; n < 4096 && off >= 0; n++) {
		int len;
		fdt_get_name(fdt, off, &len);
		for (int p = fdt_first_property_offset(fdt, off); p >= 0; p = fdt_next_property_offset(fdt, p)) {
			const char *name;
			const void *v = fdt_getprop_by_offset(fdt, p, &name, &len);
			(void)v;
		}
		fdt_stringlist_count(fdt, off, "compatible");
		fdt_stringlist_get(fdt, off, "compatible", 1, &len);
		fdt_getprop(fdt, off, "qcom,msm-id", &len);
		fdt_get_phandle(fdt, off);
		off = fdt_next_node(fdt, off, &depth);
	}
	fdt_path_offset(fdt, "/soc/qcom,board-id");
	fdt_node_offset_by_compatible(fdt, -1, "qcom,msm8916");
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 4)
		return -1;
	uint32_t bsz = data[0] | data[1] << 8 | data[2] << 16 | (uint32_t)data[3] << 24;
	data += 4; size -= 4;
	if (bsz > size)
		return -1;
	size_t osz = size - bsz;
	void *base = malloc(bsz ? bsz : 1);
	memcpy(base, data, bsz);

	/* libfdt's contract: the blob handed to the ro API passed fdt_check_header and
	 * fits in the buffer (fdt_totalsize <= buffer size). */
	if (bsz >= sizeof(struct fdt_header) && fdt_check_header(base) == 0 &&
	    fdt_totalsize(base) <= bsz) {
		fdt_check_full(base, bsz);
		walk(base);
		size_t big = bsz + osz + 4096;
		void *work = malloc(big);
		if (fdt_open_into(base, work, big) == 0) {
			void *ov = malloc(osz ? osz : 1);
			memcpy(ov, data + bsz, osz);
			if (osz >= sizeof(struct fdt_header) && fdt_check_header(ov) == 0 &&
			    fdt_totalsize(ov) <= osz) {
				if (fdt_overlay_apply(work, ov) == 0)
					walk(work);
			}
			fdt_pack(work);
			free(ov);
		}
		free(work);
	}
	free(base);
	return 0;
}
