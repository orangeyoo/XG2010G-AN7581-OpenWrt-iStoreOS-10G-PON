#ifndef MOCK_GLOBAL_DATA_H
#define MOCK_GLOBAL_DATA_H
struct global_data { unsigned long flags, ram_base, ram_size, start_addr_sp; };
extern struct global_data *gd;
#define DECLARE_GLOBAL_DATA_PTR extern struct global_data *gd
#endif
