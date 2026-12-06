# SPDX-License-Identifier: GPL-2.0-only
# Controller sources from Samsung's S5E9925 reference (c15911c6585e).
nfc-logger := ../../../../../erd/erd8825/drivers/nfc/nfc_logger
ccflags-y += -DENABLE_ESE_SPI_SECURED -DCONFIG_SEC_NFC_LOGGER
ccflags-y += -I$(srctree)/$(src)/$(nfc-logger)

obj-$(CONFIG_NXP_NFC) += nfc_sec_nxp.o
nfc_sec_nxp-y := common.o common_ese.o i2c_drv.o p73.o ese_reset.o
nfc_sec_nxp-y += $(nfc-logger)/nfc_logger.o
