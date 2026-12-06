#
# Makefile for grip sensors
#

obj-$(CONFIG_SENSORS_ISG6320)	    += isg6320.o

ifeq ($(CONFIG_MACH_S5E9925_RAINBOW),y)
obj-$(CONFIG_SENSORS_ISG6320) += sensor_core.o
sensor_core-y := ../sensorhub/utility/sensor_core.o
endif

