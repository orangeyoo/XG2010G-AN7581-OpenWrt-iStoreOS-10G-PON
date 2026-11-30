#ifndef MOCK_PART_H
#define MOCK_PART_H
struct blk_desc { unsigned long lba, blksz; };
int blk_get_device_by_str(const char *ifname, const char *dev_str,
			  struct blk_desc **desc);
#endif
