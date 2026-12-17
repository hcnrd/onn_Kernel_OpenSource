
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mediatek/
ccflags-$(CONFIG_DRM_MEDIATEK_V2) += -I$(DEVICE_MODULES_PATH)/drivers/gpu/drm/mediatek/mediatek_v2/

obj-$(CONFIG_TOUCHSCREEN_MTK) += mtk_tpd_module.o 
mtk_tpd_module-objs += mtk_tpd.o \
	tpd_button.o \
	tpd_debug.o \
	tpd_default.o \
	tpd_misc.o \
	tpd_setting.o

