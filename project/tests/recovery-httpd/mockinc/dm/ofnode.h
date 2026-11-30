#ifndef MOCK_OFNODE_H
#define MOCK_OFNODE_H
struct ofnode { long id; };
typedef struct ofnode ofnode;
static inline ofnode ofnode_null(void) { ofnode n = {0}; return n; }
static inline int ofnode_valid(ofnode n) { return n.id != 0; }
ofnode ofnode_root(void);
ofnode ofnode_by_compatible(ofnode from, const char *compatible);
const char *ofnode_read_string(ofnode node, const char *prop);
int ofnode_read_u32(ofnode node, const char *prop, unsigned int *out);
#define ofnode_for_each_subnode(node, parent) \
	for (node = ofnode_null(); (void)(parent), 0; )
#endif
