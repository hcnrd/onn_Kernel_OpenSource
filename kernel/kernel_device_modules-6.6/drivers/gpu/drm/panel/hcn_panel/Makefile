
ccflags-y += -I$(DEVICE_MODULES_PATH)/drivers/input/touchscreen/mid_tpd/

PANEL_LISTS := $(subst ",,$(CONFIG_DRM_PANEL_HCNPANEL_LIST))
obj-$(CONFIG_DRM_PANEL_HCNPANEL_OBJ) += $(foreach PANEL,$(PANEL_LISTS),panel-$(PANEL).o)
