/*
 * gzip kernel/DTB decompression (lib/zlib_inflate/decompress.c), as extlinux and
 * aboot use it. Callers decompress from the boot scratch region, so the input sits
 * at the start of a zero-padded buffer at least as large as the output buffer
 * (decompress() sizes its input window from the output length).
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <decompress.h>

#define OUT_MAX (1u << 20)

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > OUT_MAX)
		return -1;
	unsigned char *in = calloc(1, OUT_MAX);
	memcpy(in, data, size);
	if (is_gzip_package(in, size)) {
		static unsigned char *out;
		if (!out)
			out = malloc(OUT_MAX);
		unsigned int pos = 0, outlen = 0;
		decompress(in, size, out, OUT_MAX, &pos, &outlen);
	}
	free(in);
	return 0;
}
