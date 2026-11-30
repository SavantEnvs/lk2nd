/*
 * ext2 boot partition: the input is a disk image served by LK's memory block
 * device. Mount it with lib/fs's ext2 driver as lk2nd's boot scan does
 * (lk2nd/boot/boot.c: fs_mount), walk the directory tree (depth-bounded, so a
 * directory cycle does not recurse forever), read every regular file, and load
 * the extlinux.conf the boot scan looks for.
 */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#include <lib/bio.h>
#include <lib/fs.h>

void fs_init(void);

static void read_all(const char *root, int depth)
{
	struct dirhandle *dirh;
	struct dirent ent;
	char path[FS_MAX_PATH_LEN];
	static uint8_t buf[4096];

	if (depth > 8 || fs_open_dir(root, &dirh) < 0)
		return;
	while (fs_read_dir(dirh, &ent) >= 0) {
		struct filehandle *fh;
		struct file_stat st;
		if (!strcmp(ent.name, ".") || !strcmp(ent.name, "..") || !ent.name[0])
			continue;
		snprintf(path, sizeof(path), "%s/%s", root, ent.name);
		if (fs_open_file(path, &fh) < 0)
			continue;
		if (fs_stat_file(fh, &st) >= 0) {
			if (st.is_dir) {
				fs_close_file(fh);
				read_all(path, depth + 1);
				continue;
			}
			off_t off = 0;
			for (int i = 0; i < 64 && off < st.size; i++) {
				ssize_t n = fs_read_file(fh, buf, off, sizeof(buf));
				if (n <= 0)
					break;
				off += n;
			}
		}
		fs_close_file(fh);
	}
	fs_close_dir(dirh);
}

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	(void)argc; (void)argv;
	bio_init();
	fs_init();
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	/* membdev exposes whole 512-byte blocks only (lib/bio/mem.c) */
	if (size < 1024 || size > (16 << 20))
		return -1;
	void *img = malloc(size);
	memcpy(img, data, size);
	create_membdev("fuzz", img, size);

	if (fs_mount("/fuzz", "ext2", "fuzz") >= 0) {
		read_all("/fuzz", 0);
		uint8_t *f = malloc(65536);
		fs_load_file("/fuzz/extlinux/extlinux.conf", f, 65536);
		free(f);
		fs_unmount("/fuzz");
	}

	bdev_t *dev = bio_open("fuzz");
	bio_unregister_device(dev);
	bio_close(dev);
	free(img);
	return 0;
}
