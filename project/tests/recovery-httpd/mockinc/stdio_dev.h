#ifndef MOCK_STDIO_DEV_H
#define MOCK_STDIO_DEV_H
#define DEV_FLAGS_OUTPUT 1
struct stdio_dev {
	char name[16];
	unsigned int flags;
	void (*putc)(struct stdio_dev *, const char);
	void (*puts)(struct stdio_dev *, const char *);
};
int stdio_register(struct stdio_dev *dev);
struct stdio_dev *stdio_get_by_name(const char *name);
extern struct stdio_dev *stdio_devices[3];
#endif
