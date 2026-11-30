// SPDX-License-Identifier: GPL-2.0+
#include <button.h>
#include <command.h>
#include <linux/delay.h>
#include <event.h>
#include <linker_lists.h>
#include <net/httpd.h>
#include <stdio.h>
#include <time.h>

static int recovery_button_check(void)
{
	struct udevice *button;
	int ret;

	ret = button_get_by_label("reset", &button);
	if (ret)
		return 0;
	ret = button_get_state(button);
	if (ret < 0)
		printf("Reset button read failed (%d)\n", ret);
	if (ret != BUTTON_ON)
		return 0;

	if (CONFIG_AIROHA_RECOVERY_BUTTON_HOLD_MS) {
		ulong start = get_timer(0);

		/* Cancel on a release or read error, including at the deadline. */
		do {
			mdelay(20);
			if (button_get_state(button) != BUTTON_ON)
				return 0;
		} while (get_timer(start) < CONFIG_AIROHA_RECOVERY_BUTTON_HOLD_MS);

		puts("RESET held: entering Web Recovery\n");
		run_command("led $bootled_status blink 500", 0);
		ret = run_command("run boot_recovery", 0);
		run_command("led $bootled_status on", 0);
	} else {
		puts("Reset held: entering HTTP recovery\n");
		ret = uboot_httpd_start(true);
	}
	if (ret)
		printf("HTTP recovery failed (%d)\n", ret);
	return 0;
}
EVENT_SPY_SIMPLE(EVT_POST_PREBOOT, recovery_button_check);
