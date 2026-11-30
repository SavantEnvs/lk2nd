/* MBR/EBR partition table (lib/partition) over a memory block device, publishing bio subdevices. */
#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>
#include <string.h>
#include <lib/bio.h>
#include <lib/partition.h>
#include <stdio.h>

int LLVMFuzzerInitialize(int *argc, char ***argv)
{
	(void)argc; (void)argv;
	bio_init();
	return 0;
}

int LLVMFuzzerTestOneInput(const uint8_t *data, size_t size)
{
	if (size < 512 || size > (8 << 20))
		return -1;
	void *img = malloc(size);
	memcpy(img, data, size);
	create_membdev("fuzz", img, size);
	if (partition_publish("fuzz", 0) > 0) {
		/* read through each published subdevice */
		char name[32];
		uint8_t buf[512];
		for (int i = 0; i < 16; i++) {
			snprintf(name, sizeof(name), "fuzzp%d", i);
			bdev_t *p = bio_open(name);
			if (!p)
				continue;
			bio_read(p, buf, 0, sizeof(buf));
			bio_read(p, buf, p->size - 1, sizeof(buf));
			bio_close(p);
		}
	}
	partition_unpublish("fuzz");
	bdev_t *dev = bio_open("fuzz");
	bio_unregister_device(dev);
	bio_close(dev);
	free(img);
	return 0;
}
