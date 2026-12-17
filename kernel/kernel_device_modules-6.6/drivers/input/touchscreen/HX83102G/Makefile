# Makefile for the Himax touchscreen drivers.

ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mediatek/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mediatek/mid_tpd/
ccflags-$(CONFIG_DRM_MEDIATEK_V2) += -I$(DEVICE_MODULES_PATH)/drivers/gpu/drm/mediatek/mediatek_v2/

MODULE_NAME := hx83102g
ccflags-y += -DHX_MTK_K510

ifneq ($(filter y, $(CONFIG_KALLSYMS_ALL)),)
	ccflags-y += -D__KERNEL_KALLSYMS_ALL_ENABLED__
endif

ifneq ($(filter y, $(CONFIG_FB)),)
	ccflags-y += -DHX_CONFIG_FB
endif

# Generally, it is useless for this platform
# ifneq ($(filter y, $(CONFIG_DRM)),)
# 	ccflags-y += -DHX_CONFIG_DRM
# endif

ifneq ($(filter m, $(CONFIG_TOUCHSCREEN_HIMAX_COMMON)),)
  ccflags-y += -D__HIMAX_MOD__
endif
# obj-y += himax_modular_table.o

ifneq ($(filter y m, $(CONFIG_TOUCHSCREEN_HIMAX_INSPECT)),)
	$(MODULE_NAME)-objs += himax_inspection.o
endif

ifneq ($(filter y m, $(CONFIG_TOUCHSCREEN_HIMAX_IC_HX83102E)),)
    ccflags-y += -D__HIMAX_HX83102E_MOD__
	$(MODULE_NAME)-objs += himax_debug.o
	$(MODULE_NAME)-objs += himax_ic_HX83102e.o
endif

ifneq ($(filter m, $(CONFIG_TOUCHSCREEN_HIMAX_COMMON)),)
  ccflags-y += -D__HIMAX_MOD__
  $(MODULE_NAME)-objs += himax_common.o
  $(MODULE_NAME)-objs += himax_platform.o
  $(MODULE_NAME)-objs += himax_ic_core.o
  ifneq ($(filter y, $(CONFIG_TOUCHSCREEN_HIMAX_EMBEDDED_FIRMWARE)),)
    ccflags-y += -DHX_FIRMWARE_HEADER
    $(MODULE_NAME)-objs += himax_firmware.o
  endif
  obj-m += $(MODULE_NAME).o
endif

ifneq ($(filter y, $(CONFIG_TOUCHSCREEN_HIMAX_COMMON)),)
  $(MODULE_NAME)-objs += himax_common.o
  $(MODULE_NAME)-objs += himax_platform.o
  $(MODULE_NAME)-objs += himax_ic_core.o
  ifneq ($(filter y, $(CONFIG_TOUCHSCREEN_HIMAX_EMBEDDED_FIRMWARE)),)
	ccflags-y += -DHX_FIRMWARE_HEADER
	$(MODULE_NAME)-objs += himax_firmware.o
  endif
  obj-y += $(MODULE_NAME).o
endif

subdir-ccflags-y := -Wall -Werror \
	$(call cc-disable-warning, unused-but-set-variable) \
	$(call cc-disable-warning, unused-variable)
