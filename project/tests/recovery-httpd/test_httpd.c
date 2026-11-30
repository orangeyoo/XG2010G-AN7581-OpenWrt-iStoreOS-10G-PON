/* SPDX-License-Identifier: GPL-2.0+ */
/* HTTP application-layer host tests for the XG2010G recovery httpd.c.
 *
 * REAL-C EXTRACTION, NOT FULL LWIP: these drive the production httpd.c
 * through its real lwIP-facing entry points (httpd_post_begin/receive_data/
 * finished, fs_open_custom/fs_read_custom/fs_close_custom and the job pump)
 * against a host mock. This is not a lwIP/TCP integration test and makes no
 * claim about socket behavior, segmentation or the real tcp callbacks. */
#include "mock_uboot.h"
#include <linux/string.h>
#include <lwip/apps/fs.h>
#include <lwip/pbuf.h>
#include <mapmem.h>
#include "xr_restore/xr_restore_adapter.h"
#include "xr_restore_adapter.h" /* direct: production header under test */

int httpd_post_begin(void *connection, const char *uri,
		     const char *http_request, u16_t http_request_len,
		     int content_len, char *response_uri,
		     u16_t response_uri_len, u8_t *post_auto_wnd);
void httpd_post_receive_data(void *connection, struct pbuf *p);
void httpd_post_finished(void *connection, char *response_uri,
			 u16_t response_uri_len);
int fs_open_custom(struct fs_file *file, const char *name);
int fs_read_custom(struct fs_file *file, char *buffer, int count);
void fs_close_custom(struct fs_file *file);
void httpd_host_init_state(void);
void httpd_host_poll(void);
int httpd_host_executing(void);
void mock_net_rx_hook(void (*fn)(void));
extern unsigned long mock_net_rx_calls;
extern char mock_last_command[256];

static int failures, checks;
#define CHECK(cond, name) do { \
	checks++; \
	if (!(cond)) { failures++; printf("FAIL %s (line %d)\n", name, __LINE__); } \
} while (0)

#define SESS 170ULL
#define PAGE 2048u
#define ERASEB ((uint64_t)128 * 1024)
#define WIN ((size_t)1024 * 1024)
#define DEV8M ((uint64_t)8 * 1024 * 1024)
#define DEV512M ((uint64_t)512 * 1024 * 1024)

static char response_uri[128];
static unsigned char *winbuf, *bootbuf;

static struct pbuf *pbuf_chunk(const unsigned char *data, u16_t len)
{
	struct pbuf *p = calloc(1, sizeof(*p));

	p->payload = malloc(len);
	memcpy(p->payload, data, len);
	p->tot_len = p->len = len;
	return p;
}

static int do_post(const char *uri, const void *body, int len)
{
	const unsigned char *p = body;
	u8_t wnd = 0;
	int left = len;

	if (httpd_post_begin((void *)1, uri, "", 0, len, response_uri,
			     sizeof(response_uri), &wnd) != ERR_OK) {
		strlcpy(response_uri, "/api/error", sizeof(response_uri));
		return -1;
	}
	while (left > 0) {
		u16_t chunk = left > 512 ? 512 : (u16_t)left;
		struct pbuf *pb = pbuf_chunk(p, chunk);

		/* httpd_post_receive_data owns and frees the pbuf, like lwIP. */
		httpd_post_receive_data((void *)1, pb);
		p += chunk;
		left -= chunk;
	}
	httpd_post_finished((void *)1, response_uri, sizeof(response_uri));
	return 0;
}

static const char *get_and_keep(const char *uri, struct fs_file *file)
{
	memset(file, 0, sizeof(*file));
	if (!fs_open_custom(file, uri))
		return NULL;
	return (const char *)file->data;
}

static void drain_reply(void)
{
	struct fs_file file;

	if (fs_open_custom(&file, "/api/reply"))
		fs_close_custom(&file);
}

static void hex_digest(const void *data, size_t n, char out[65])
{
	unsigned char d[32];
	int i;

	sha256_csum_wd(data, (unsigned)n, d, CHUNKSZ_SHA256);
	for (i = 0; i < 32; i++)
		sprintf(out + i * 2, "%02x", d[i]);
	out[64] = 0;
}

static void fresh(uint64_t dev)
{
	xr_restore_host_reset();
	mock_init(dev, PAGE, (uint32_t)ERASEB);
	httpd_host_init_state();
	mock_net_rx_hook(NULL);
}

/* Reentrancy probe: runs exactly where lwIP would call back from inside the
 * RX pump during job execution. */
static int probe_executing, probe_post_rejected, probe_get_ok, probe_dl_busy;
static void reentrancy_probe(void)
{
	struct fs_file file;
	u8_t wnd = 0;
	char uri[128];

	if (probe_executing)
		return;
	probe_executing = 1;
	probe_executing = httpd_host_executing();
	probe_post_rejected = httpd_post_begin((void *)2, "/api/task", "", 0, 16,
					       uri, sizeof(uri), &wnd) != ERR_OK;
	memset(&file, 0, sizeof(file));
	probe_get_ok = fs_open_custom(&file, "/api/device") == 1;
	if (probe_get_ok)
		fs_close_custom(&file);
	memset(&file, 0, sizeof(file));
	if (fs_open_custom(&file, "/api/download/1/0/16") == 1) {
		probe_dl_busy = strstr((const char *)file.data, "busy") != NULL;
		fs_close_custom(&file);
	}
}

static int stage_window(int id, uint64_t off, unsigned char fill)
{
	char task[512], hex[65];

	memset(winbuf, fill, WIN);
	if (do_post("/api/physical-upload?session=170", winbuf, (int)WIN))
		return -1;
	hex_digest(winbuf, WIN, hex);
	snprintf(task, sizeof(task),
		 "{\"operation\":\"physical-window\",\"session\":%llu,"
		 "\"upload_id\":%d,\"target\":\"nand0\",\"offset\":%llu,"
		 "\"size\":%zu,\"sha256\":\"%s\"}",
		 SESS, id, (unsigned long long)off, WIN, hex);
	if (do_post("/api/task", task, (int)strlen(task)))
		return -2;
	drain_reply();
	httpd_host_poll();
	return 0;
}

int main(void)
{
	struct xr_status st;
	struct fs_file file;
	const char *body;
	char task[512], hex[65];
	uint64_t off;
	unsigned uid;

	winbuf = malloc(WIN);
	bootbuf = malloc(PW_BOOT_END);
	if (!winbuf || !bootbuf)
		return 2;

	/* 1. Versioned capability with the real 512 MiB geometry. */
	fresh(DEV512M);
	body = get_and_keep("/api/device", &file);
	CHECK(body != NULL, "capability endpoint responds");
	if (body) {
		CHECK(strstr(body, "\"xr_restore\":{") != NULL, "capability block");
		CHECK(strstr(body, "\"version\":2") != NULL, "capability version 2");
		CHECK(strstr(body, "\"enabled\":true") != NULL,
		      "capability enabled=true in host opt-in build");
		CHECK(strstr(body, "\"device_bytes\":536870912") != NULL,
		      "capability 512MiB device");
		CHECK(strstr(body, "\"erase_bytes\":131072") != NULL,
		      "capability 128KiB erase");
		CHECK(strstr(body, "\"page_bytes\":2048") != NULL,
		      "capability 2KiB page");
		CHECK(strstr(body, "\"data_max_window\":1048576") != NULL,
		      "capability data window cap 1MiB");
		CHECK(strstr(body, "\"boot_window\":2097152") != NULL,
		      "capability boot window 2MiB");
		CHECK(strstr(body, "\"auth\":\"none\"") != NULL,
		      "capability does not claim authentication");
		fs_close_custom(&file);
	}

	/* 2. Boot upload before any session is refused outright. */
	memset(bootbuf, 0xa5, PW_BOOT_END);
	CHECK(do_post("/api/upload-boot?session=170", bootbuf,
		      (int)PW_BOOT_END) != 0, "boot upload without session refused");

	/* 3. The flash-all bypass stays closed in this build. */
	CHECK(do_post("/api/upload-all-flash", bootbuf, (int)PW_BOOT_END) != 0,
	      "flash-all admission stays gated");

	/* 4. Open as a pumped job: sweep keeps RX serviced, zero erases. */
	fresh(DEV8M);
	snprintf(task, sizeof(task),
		 "{\"operation\":\"physical-open\",\"session\":%llu,"
		 "\"upload_id\":1,\"target\":\"nand0\",\"offset\":%llu,"
		 "\"end\":%llu}",
		 SESS, (unsigned long long)PW_BOOT_END,
		 (unsigned long long)DEV8M);
	CHECK(do_post("/api/task", task, (int)strlen(task)) == 0 &&
	      !strcmp(response_uri, "/api/reply"), "physical-open queued");
	drain_reply();
	{
		unsigned long before = mock_net_rx_calls;
		httpd_host_poll();
		CHECK(mock_net_rx_calls > before,
		      "whole-device sweep kept RX serviced");
	}
	xr_restore_status(&st);
	CHECK(st.session_open == 1 && st.precheck == 1 &&
	      st.scope_start == PW_BOOT_END, "open job opened the session");
	CHECK(mock.erase_calls == 0 && mock.write_calls == 0,
	      "open precheck is read-only");

	/* 5. Window execution: pump fires, reentrancy fenced. */
	probe_executing = probe_post_rejected = probe_get_ok = probe_dl_busy = 0;
	mock_net_rx_hook(reentrancy_probe);
	uid = 1;
	CHECK(stage_window(++uid, PW_BOOT_END, 0x41) == 0,
	      "window 1 staged and run");
	mock_net_rx_hook(NULL);
	CHECK(probe_executing == 1, "reentrancy probe ran inside execution");
	CHECK(probe_post_rejected == 1, "new POST during execution refused");
	CHECK(probe_get_ok == 1, "read-only status GET allowed during execution");
	CHECK(probe_dl_busy == 1, "download GET during execution refused busy");
	xr_restore_status(&st);
	CHECK(st.next_offset == PW_BOOT_END + WIN && st.verified_windows == 1,
	      "window 1 verified");

	/* 6. Boot attempts before coverage: upload and operation both refused. */
	CHECK(do_post("/api/upload-boot?session=170", bootbuf,
		      (int)PW_BOOT_END) != 0, "boot upload before coverage refused");
	snprintf(task, sizeof(task),
		 "{\"operation\":\"physical-boot\",\"session\":%llu,"
		 "\"upload_id\":%d,\"target\":\"nand0\",\"sha256\":\"%s\"}",
		 SESS, 2, "0000000000000000000000000000000000000000000000000000000000000000");
	CHECK(do_post("/api/task", task, (int)strlen(task)) == 0 &&
	      !strcmp(response_uri, "/api/error"),
	      "physical-boot without boot upload refused");

	/* 7. Finish the data coverage. */
	for (off = PW_BOOT_END + WIN; off < DEV8M; off += WIN)
		CHECK(stage_window(++uid, off, (unsigned char)uid) == 0,
		      "coverage window staged and run");
	xr_restore_status(&st);
	CHECK(st.next_offset == DEV8M, "full data coverage reached");

	/* 8. Wrong-session and wrong-size boot uploads refused. */
	CHECK(do_post("/api/upload-boot?session=999", bootbuf,
		      (int)PW_BOOT_END) != 0, "boot upload wrong session refused");
	CHECK(do_post("/api/upload-boot?session=170", bootbuf,
		      (int)PW_BOOT_END - 1024) != 0,
	      "boot upload wrong size refused");

	/* 9. Boot upload at coverage, then the single full boot window. */
	memset(bootbuf, 0xa5, PW_BOOT_END);
	CHECK(do_post("/api/upload-boot?session=170", bootbuf,
		      (int)PW_BOOT_END) == 0 &&
	      !strcmp(response_uri, "/api/reply"), "boot upload admitted");
	hex_digest(bootbuf, PW_BOOT_END, hex);
	snprintf(task, sizeof(task),
		 "{\"operation\":\"physical-boot\",\"session\":%llu,"
		 "\"upload_id\":%u,\"target\":\"nand0\",\"sha256\":\"%s\"}",
		 SESS, ++uid, hex); /* the boot upload bumped the id counter */
	CHECK(do_post("/api/task", task, (int)strlen(task)) == 0 &&
	      !strcmp(response_uri, "/api/reply"), "physical-boot staged");
	drain_reply();
	httpd_host_poll();
	xr_restore_status(&st);
	CHECK(st.boot_done == 1 && st.boot_window == 0,
	      "boot window verified, terminal");
	{
		int b;
		for (b = 0; b < 16; b++)
			if (!mock_block_is_uniform(b, 0xa5)) {
				CHECK(0, "boot bytes at fixed blocks");
				break;
			}
	}
	CHECK(mock.erase_calls == DEV8M / ERASEB, "every block erased exactly once");

	/* 10. Terminal: no uploads, no replay, no new session work. */
	CHECK(do_post("/api/physical-upload?session=170", winbuf, (int)WIN) != 0,
	      "data upload after boot refused");
	CHECK(do_post("/api/upload-boot?session=170", bootbuf,
		      (int)PW_BOOT_END) != 0, "boot upload after boot refused");
	snprintf(task, sizeof(task),
		 "{\"operation\":\"physical-boot\",\"session\":%llu,"
		 "\"upload_id\":%u,\"target\":\"nand0\",\"sha256\":\"%s\"}",
		 SESS, uid + 1, hex);
	CHECK(do_post("/api/task", task, (int)strlen(task)) == 0 &&
	      !strcmp(response_uri, "/api/error"), "boot replay refused");
	snprintf(task, sizeof(task),
		 "{\"operation\":\"physical-open\",\"session\":%llu,"
		 "\"upload_id\":1,\"target\":\"nand0\",\"offset\":%llu,"
		 "\"end\":%llu}",
		 SESS + 1, (unsigned long long)PW_BOOT_END,
		 (unsigned long long)DEV8M);
	CHECK(do_post("/api/task", task, (int)strlen(task)) == 0 &&
	      !strcmp(response_uri, "/api/reply"), "open attempt still queues");
	drain_reply();
	httpd_host_poll();
	body = get_and_keep("/api/task", &file);
	CHECK(body && strstr(body, "\"physical\":{\"version\":2,\"boot_done\":1") != NULL,
	      "result reports versioned terminal boot state");
	if (body)
		fs_close_custom(&file);
	xr_restore_status(&st);
	CHECK(st.session_open == 1 && st.session == SESS,
	      "no second session opened (reservation held)");

	/* 11. Write-path admissions remain closed in this build. */
	CHECK(do_post("/api/task", "{\"operation\":\"flash-all\"}", 25) == 0 &&
	      !strcmp(response_uri, "/api/error"),
	      "flash-all task refused by policy fence");
	CHECK(do_post("/api/task",
		      "{\"operation\":\"command\",\"command\":\"help\"}", 38) == 0 &&
	      !strcmp(response_uri, "/api/error"),
	      "generic command execution refused by policy fence");

	printf("httpd: %d checks, %d failures\n", checks, failures);
	free(winbuf);
	free(bootbuf);
	mock_release();
	return failures ? 1 : 0;
}
