#
# SPDX-License-Identifier: GPL-2.0-or-later
#
# LCM related
ccflags-$(CONFIG_DRM_MEDIATEK_V2) += -I$(DEVICE_MODULES_PATH)/drivers/gpu/drm/mediatek/mediatek_v2/
ccflags-$(CONFIG_MTK_FB) += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/video/

# TCPC
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/typec/tcpc/inc
# CAM related
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/imgsensor/inc/


ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/imgsensor/src/common/v1/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/imgsensor/src/isp4_t/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/imgsensor/src/isp4_t/camera_hw/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/misc/mediatek/mmdvfs/
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/i2c/busses/
subdir-ccflags-y += -DNO_I2C_MTK

# hcnstub for earlyparam
obj-m += hcnstub_earlyparam.o

# hcn chardevice stub
MODULE_NAME := hcnstub
$(MODULE_NAME)-objs += hcnstub_chardev.o hcnstub_plat.o
obj-m += $(MODULE_NAME).o

