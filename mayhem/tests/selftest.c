/*
 * Known-answer tests over the lk2nd libraries the fuzz targets exercise: each test
 * parses a committed fixture and checks the decoded values. Prints one
 * "PASS <name>" / "FAIL <name>: <why>" line per test; mayhem/test.sh counts them.
 * Usage: lk2nd_selftest <dir holding the fixtures>
 * Built twice: 64-bit for the libraries, and with SELFTEST_DT -m32 for dev_tree.c,
 * which (like the ARM bootloader) keeps pointers, even stack ones, in 32-bit fields.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <lib/bio.h>
#include <lib/fs.h>
#include <lib/partition.h>
#include <libfdt.h>
#include <ufdt_overlay.h>
#include <libufdt_sysdeps.h>
#include <decompress.h>
#include <dev_tree.h>

void fs_init(void);
int open(const char *path, int flags, ...);
ssize_t read(int fd, void *buf, size_t n);
int close(int fd);
void exit(int status);

static const char *dir;
static int failures;

#define CHECK(name, cond, why) do { if (cond) printf("PASS %s\n", name); \
	else { printf("FAIL %s: %s\n", name, why); failures++; } } while (0)

static uint8_t *load(const char *rel, size_t *len)
{
	char p[512];
	snprintf(p, sizeof(p), "%s/%s", dir, rel);
	int fd = open(p, 0);
	if (fd < 0) { printf("FAIL load: cannot open %s\n", p); exit(1); }
	size_t cap = 1 << 20, n = 0;
	uint8_t *b = malloc(cap);
	ssize_t r;
	while ((r = read(fd, b + n, cap - n)) > 0) n += r;
	close(fd);
	*len = n;
	return b;
}

static void test_ext2(void)
{
	size_t len;
	uint8_t *img = load("ext2/testsuite/boot.ext2", &len);
	create_membdev("t", img, len);
	CHECK("ext2_mount", fs_mount("/t", "ext2", "t") == 0, "mount failed");

	char buf[64] = {0};
	ssize_t n = fs_load_file("/t/hello.txt", buf, sizeof(buf) - 1);
	CHECK("ext2_read_small", n == 12 && !strcmp(buf, "hello lk2nd\n"), "wrong hello.txt content");

	filehandle *fh;
	struct file_stat st = {0};
	int ok = fs_open_file("/t/big.bin", &fh) == 0 && fs_stat_file(fh, &st) == 0;
	CHECK("ext2_stat", ok && !st.is_dir && st.size == 70000, "big.bin stat wrong");
	if (ok) {
		/* spans direct and indirect blocks with 1 KiB blocks */
		uint8_t *big = calloc(1, 70000);
		ssize_t r = fs_read_file(fh, big, 0, 70000);
		int allA = r == 70000;
		for (int i = 0; allA && i < 70000; i++)
			allA = big[i] == 'A';
		CHECK("ext2_read_indirect", allA, "big.bin content wrong");
		free(big);
		fs_close_file(fh);
	}

	dirhandle *dh;
	struct dirent de;
	int seen = 0;
	if (fs_open_dir("/t/dtbs/qcom", &dh) == 0) {
		while (fs_read_dir(dh, &de) >= 0)
			if (!strcmp(de.name, "msm8916-mtp.dtb"))
				seen++;
		fs_close_dir(dh);
	}
	CHECK("ext2_readdir", seen == 1, "msm8916-mtp.dtb not listed in /dtbs/qcom");
	ok = fs_open_file("/t/extlinux", &fh) == 0 && fs_stat_file(fh, &st) == 0 && st.is_dir;
	CHECK("ext2_stat_dir", ok, "extlinux is not a directory");
	fs_unmount("/t");
}

static void test_partition(void)
{
	size_t len;
	uint8_t *img = load("partition/testsuite/mbr.img", &len);
	create_membdev("d", img, len);
	int n = partition_publish("d", 0);
	CHECK("mbr_count", n == 2, "expected 2 partitions");
	bdev_t *p0 = bio_open("dp0"), *p1 = bio_open("dp1");
	CHECK("mbr_sizes", p0 && p1 && p0->size == 8 * 512 && p1->size == 6 * 512, "wrong sizes");
	uint8_t b = 0;
	CHECK("mbr_read", p1 && bio_read(p1, &b, 0, 1) == 1 && b == 0x11, "wrong partition data");
}

static void test_gzip(void)
{
	size_t len;
	uint8_t *gz = load("gzip/testsuite/payload.gz", &len);
	unsigned char out[128] = {0};
	unsigned int pos = 0, outlen = 0;
	CHECK("gzip_detect", is_gzip_package(gz, len), "not detected as gzip");
	int r = decompress(gz, len, out, sizeof(out), &pos, &outlen);
	CHECK("gzip_inflate", r == 0 && outlen == 25 && !memcmp(out, "lk2nd known gzip payload\n", 25),
	      "wrong decompressed payload");
}

static void test_fdt(void)
{
	size_t len;
	uint8_t *bin = load("ufdt/testsuite/board_ov.bin", &len);
	uint32_t bsz = bin[0] | bin[1] << 8 | bin[2] << 16 | (uint32_t)bin[3] << 24;
	size_t osz = len - 4 - bsz;
	/* libfdt wants 8-byte aligned blobs */
	void *base = malloc(bsz), *ov = malloc(osz);
	memcpy(base, bin + 4, bsz);
	memcpy(ov, bin + 4 + bsz, osz);

	int plen;
	const char *model = fdt_getprop(base, 0, "model", &plen);
	CHECK("fdt_model", model && !strcmp(model, "Test MSM8916"), "wrong model");
	const uint32_t *id = fdt_getprop(base, 0, "qcom,msm-id", &plen);
	CHECK("fdt_msm_id", id && plen == 8 && fdt32_to_cpu(id[0]) == 206 && fdt32_to_cpu(id[1]) == 0x10000,
	      "wrong qcom,msm-id");
	CHECK("fdt_compat", fdt_stringlist_count(base, 0, "compatible") == 2, "wrong compatible count");

	void *copy = malloc(bsz);
	memcpy(copy, base, bsz);
	struct fdt_header *m = ufdt_install_blob(copy, bsz);
	struct fdt_header *res = m ? ufdt_apply_overlay(m, bsz, ov, osz) : NULL;
	CHECK("ufdt_apply", res != NULL, "overlay failed");
	if (res) {
		int off = fdt_path_offset(res, "/soc/serial@78b0000");
		const char *s = off >= 0 ? fdt_getprop(res, off, "status", &plen) : NULL;
		CHECK("ufdt_label_target", s && !strcmp(s, "okay"), "status not okay after overlay");
		off = fdt_path_offset(res, "/chosen");
		s = off >= 0 ? fdt_getprop(res, off, "stdout-path", &plen) : NULL;
		CHECK("ufdt_path_target", s && !strcmp(s, "serial0"), "stdout-path missing");
		dto_free(res);
	}
}

#ifdef SELFTEST_DT
static void test_dev_tree(void)
{
	size_t len;
	uint8_t *img = load("dt_appended/testsuite/zimage_dtb.bin", &len);
	uint8_t *k = malloc(len);
	memcpy(k, img, len);
	void *tags = calloc(1, len);
	void *r = dev_tree_appended(k, len, 0, tags);
	int plen;
	const char *model = r ? fdt_getprop(r, 0, "model", &plen) : NULL;
	CHECK("dt_appended_match", r == tags && model && !strcmp(model, "Test MSM8916"),
	      "msm8916 DTB not selected from appended chain");

	uint8_t *t = load("dt_table/testsuite/qcdt_v3.bin", &len);
	uint32_t hdr = 0;
	struct dt_entry e = {0};
	CHECK("qcdt_validate", dev_tree_validate((struct dt_table *)t, 2048, &hdr) == 0 && hdr == 2048,
	      "QCDT v3 header rejected");
	CHECK("qcdt_entry", dev_tree_get_entry_info((struct dt_table *)t, &e) == 0 &&
	      e.platform_id == 206 && e.variant_id == 8 && e.offset == 56,
	      "QCDT entry not matched");
}
#endif

#ifdef SELFTEST_GPT
int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size);
int partition_get_index(const char *name);
unsigned long long partition_get_size(int index);
unsigned long long partition_get_offset(int index);

static void test_gpt(void)
{
	size_t len;
	uint8_t *disk = load("gpt/testsuite/gpt.img", &len);
	/* the gpt harness serves the buffer as the eMMC and runs partition_read_table() */
	LLVMFuzzerTestOneInput(disk, len);
	int i = partition_get_index("dtbo");
	CHECK("gpt_lookup", i >= 0, "dtbo not found in GPT");
	CHECK("gpt_extent", i >= 0 && partition_get_offset(i) == 48 * 512 && partition_get_size(i) == 4 * 512,
	      "wrong dtbo offset/size");
}
#endif

int main(int argc, char **argv)
{
	dir = argc > 1 ? argv[1] : "mayhem";
#if defined(SELFTEST_DT)
	test_dev_tree();
#elif defined(SELFTEST_GPT)
	test_gpt();
#else
	bio_init();
	fs_init();
	test_ext2();
	test_partition();
	test_gzip();
	test_fdt();
#endif
	return failures ? 1 : 0;
}
