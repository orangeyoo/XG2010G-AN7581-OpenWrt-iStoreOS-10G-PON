#ifndef MOCK_HTTPD_JSON_H
#define MOCK_HTTPD_JSON_H
/* Reuse the real U-Boot header (read-only reference tree) so the JSON
 * parser semantics under test are production code. Offline host fixture.
 * Preamble supplies what U-Boot's own include web provides there. */
#include <stdbool.h>
#include <string.h>
#include <linux/types.h>
#ifndef ARRAY_SIZE
#define ARRAY_SIZE(a) (sizeof(a) / sizeof((a)[0]))
#endif
/* Default is the reference tree next to the checkout; run-http.sh passes
 * -DUBOOT_REF_HTTPD_JSON when UBOOT_REF_INC points somewhere else. */
#ifndef UBOOT_REF_HTTPD_JSON
#define UBOOT_REF_HTTPD_JSON "../../../../../../uboot-an758x-pbs05/include/net/httpd-json.h"
#endif
#include UBOOT_REF_HTTPD_JSON
#endif
