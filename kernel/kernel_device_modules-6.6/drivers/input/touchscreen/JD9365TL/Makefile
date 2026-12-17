ccflags-y += -DCONFIG_TOUCHSCREEN_JADARD_DEBUG=y
ccflags-y += -DCONFIG_TOUCHSCREEN_JADARD_SORTING=y

ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mediatek/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mediatek/mid_tpd/
ccflags-$(CONFIG_DRM_MEDIATEK_V2) += -I$(DEVICE_MODULES_PATH)/drivers/gpu/drm/mediatek/mediatek_v2/

MODULE_NAME := jd9365tl

# user load with GKI feature
# ifeq ($(TARGET_BUILD_VARIANT), user)
ccflags-y += -D__JADARD_GKI__
# endif

# Makefile for the Jadard touchscreen drivers.
ifeq ($(CONFIG_TOUCHSCREEN_JADARD_MODULE), y)
	obj-y += jadard_module.o
	obj-y += jadard_ic_JD9365TL.o
	obj-y += jadard_common.o jadard_platform.o
	obj-y += jadard_debug.o
	obj-y += jadard_sorting.o
	obj-$(CONFIG_JD_HID) += jadard_hid.o

else ifeq ($(CONFIG_TOUCHSCREEN_JADARD_MODULE), m)
	ccflags-y += -D__JADARD_KMODULE__

	$(MODULE_NAME)-objs := jadard_module.o
	$(MODULE_NAME)-objs += jadard_ic_JD9365TL.o
	$(MODULE_NAME)-objs += jadard_common.o jadard_platform.o
	$(MODULE_NAME)-objs += jadard_debug.o
	$(MODULE_NAME)-objs += jadard_sorting.o
	obj-m += $(MODULE_NAME).o

endif
