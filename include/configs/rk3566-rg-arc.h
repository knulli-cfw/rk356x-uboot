/* SPDX-License-Identifier: GPL-2.0+ */

#ifndef __CONFIGS_RK3566_RG_ARC_H
#define __CONFIGS_RK3566_RG_ARC_H

#include <configs/rk3568_common.h>

#ifndef CONFIG_SPL_BUILD

#undef ROCKCHIP_DEVICE_SETTINGS
#define ROCKCHIP_DEVICE_SETTINGS \
		"stdout=serial,vidconsole\0" \
		"stderr=serial,vidconsole\0"

/*
 * Knulli/JELOS SD card layout:
 *   Sector 64  (32K)  : idbloader
 *   Sector 16384 (8M) : uboot.img
 *   GPT part 1 (16M+) : vfat boot partition (extlinux/, bootable flag set)
 *   GPT part 2        : userdata
 *
 * The generic __ANBERNIC_BOOT__ bootcmd hardcodes "setenv distro_bootpart 3"
 * which causes "** Invalid partition 3 **" on this 2-partition layout.
 * Override to let scan_dev_for_boot_part auto-detect the bootable partition.
 */
#undef CONFIG_BOOTCOMMAND
#define CONFIG_BOOTCOMMAND \
	"boot_fit;" \
	"boot_android ${devtype} ${devnum};" \
	"run distro_bootcmd;"

#endif
#endif
