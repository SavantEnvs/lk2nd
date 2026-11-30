/*
 * extlinux.conf on a boot partition (lk2nd/boot/extlinux.c): lk2nd_try_extlinux()
 * is called on a mount point, exactly as lk2nd's boot scan does. The mount is a
 * tiny read-only filesystem registered through lib/fs's public fs_register_type()
 * whose only file, /extlinux/extlinux.conf, holds the fuzz input; every other path
 * is absent, so the parse/normalise/lookup logic runs and the boot itself is never
 * attempted.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <err.h>
#include <lib/bio.h>
#include <lib/fs.h>

void lk2nd_try_extlinux(const char *root);

static const uint8_t *cur_data;
static size_t cur_size;
static int dummy;

static status_t m_mount(struct bdev *d, fscookie **c) { (void)d; *c = (fscookie *)&dummy; return 0; }
static status_t m_unmount(fscookie *c) { (void)c; return 0; }
static status_t m_open(fscookie *c, const char *path, filecookie **f)
{
	(void)c;
	if (strcmp(path, "/extlinux/extlinux.conf"))
		return ERR_NOT_FOUND;
	*f = (filecookie *)&dummy;
	return 0;
}
static status_t m_stat(filecookie *f, struct file_stat *st)
{
	(void)f;
	st->is_dir = false;
	st->size = cur_size;
	return 0;
}
static ssize_t m_read(filecookie *f, void *buf, off_t off, size_t len)
{
	(void)f;
	if (off < 0 || (size_t)off >= cur_size)
		return 0;
	if (len > cur_size - off)
		len = cur_size - off;
	memcpy(buf, cur_data + off, len);
	return len;
}
static status_t m_close(filecookie *f) { (void)f; return 0; }

static const struct fs_api conf_fs = {
	.mount = m_mount, .unmount = m_unmount, .open = m_open,
	.stat = m_stat, .read = m_read, .close = m_close,
};

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	(void)argc; (void)argv;
	static uint8_t blk[512];
	bio_init();
	create_membdev("boot", blk, sizeof(blk));
	fs_register_type("conffs", &conf_fs);
	if (fs_mount("/boot", "conffs", "boot") < 0)
		abort();
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size > (1 << 20))
		return -1;
	cur_data = data;
	cur_size = size;
	lk2nd_try_extlinux("/boot");
	return 0;
}
