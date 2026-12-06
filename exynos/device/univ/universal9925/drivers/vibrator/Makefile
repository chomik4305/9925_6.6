# SPDX-License-Identifier: GPL-2.0
obj-$(CONFIG_INPUT_CS40L26_I2C) += input-cs40l26-i2c.o
obj-$(CONFIG_INPUT_CS40L26_I2C) += cirrus-cl-dsp.o sec_vibrator_inputff_module.o

input-cs40l26-i2c-y := cs40l26/cs40l26.o cs40l26/cs40l26-tables.o \
	cs40l26/cs40l26-sysfs.o cs40l26/cs40l26-i2c.o
input-cs40l26-i2c-$(CONFIG_DEBUG_FS) += cs40l26/cs40l26-debugfs.o
sec_vibrator_inputff_module-y := sec_vibrator_inputff.o sec_vibrator_inputff_sysfs.o

cirrus-cl-dsp-y := cl_dsp.o
cirrus-cl-dsp-$(CONFIG_DEBUG_FS) += cl_dsp-debugfs.o

obj-$(CONFIG_INPUT_CS40L26_I2C) += cs40l26/cs40l26-a2h.o
