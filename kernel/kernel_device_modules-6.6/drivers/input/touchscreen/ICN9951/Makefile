
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mediatek/
ccflags-$(CONFIG_DRM_MEDIATEK_V2) += -I$(DEVICE_MODULES_PATH)/drivers/gpu/drm/mediatek/mediatek_v2/

MODULE_NAME := icn9951
obj-m += $(MODULE_NAME).o

icn9951-objs := cts_driver.o
icn9951-objs += cts_core.o
icn9951-objs += cts_sfctrlv2.o
icn9951-objs += cts_spi_flash.o
icn9951-objs += cts_firmware.o
icn9951-objs += cts_test.o
icn9951-objs += cts_charger_detect.o
icn9951-objs += cts_earjack_detect.o
icn9951-objs += cts_tcs.o
icn9951-objs += cts_platform.o
icn9951-objs += cts_tool.o
icn9951-objs += cts_sysfs.o
icn9951-objs += cts_strerror.o
icn9951-objs += cts_oem.o

subdir-ccflags-y := -Wall -Werror $(call cc-disable-warning, unused-but-set-variable)
