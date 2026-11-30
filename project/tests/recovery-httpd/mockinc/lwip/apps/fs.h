#ifndef MOCK_LWIP_FS_H
#define MOCK_LWIP_FS_H
#include <lwip/arch.h>
#define FS_READ_EOF -1
#define FS_READ_DELAYED -2
#define FS_FILE_FLAGS_HEADER_INCLUDED 0x01
struct fs_file {
	const char *data;
	int len;
	int index;
	void *pextension;
	u8_t flags;
};
#endif
