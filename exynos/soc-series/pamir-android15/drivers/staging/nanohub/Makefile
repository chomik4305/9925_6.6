#
# Makefile for nanohub
#

obj-$(CONFIG_NANOHUB) += nanohub.o
nanohub-y := chub.o chub_bootup.o chub_dbg.o chub_log.o chub_exynos.o
nanohub-y += chub_ipc_if.o ipc_chub.o ipc_chub_ap.o ipc_common.o ipc_hw.o
nanohub-$(CONFIG_SENSOR_DRV) += main.o comms.o

# r0s uses the legacy Samsung SSP HAL interfaces.
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += ssp_dev.o ssp_i2c.o ssp_data.o ssp_sysfs.o ssp_firmware.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += ssp_debug.o ssp_dump.o factory/sensors.o factory/accelerometer.o factory/gyroscope.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += factory/magnetometer.o factory/barometer.o factory/light.o factory/proximity.o ssp_iio.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += ssp_iio_kfifo.o factory/accel_icm42632m.o factory/gyro_icm42632m.o factory/accel_lsm6dso.o factory/gyro_lsm6dso.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += factory/light_stk33910.o factory/prox_stk33910.o factory/light_stk33911.o factory/prox_stk33911.o factory/light_stk33915.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += factory/prox_stk33915.o factory/light_tmd4912.o factory/prox_tmd4912.o factory/light_tmd4907.o factory/prox_tmd4907.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += factory/thermistor.o factory/flip_cover_detector.o factory/magnetic_ak09918c.o factory/baro_lps22hhtr.o factory/baro_lps25hhtr.o
nanohub-$(CONFIG_R0S_SENSORHUB_SSP) += ssp_sensorhub.o ssp_comm.o factory/mcu_chub.o ssp_platform.o
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_SSP=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -I$(ROOT_DIR)/exynos/device/univ/universal9925/include
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -I$(ROOT_DIR)/exynos/device/erd/erd8825/include
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_ICM42632M=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_LSM6DSO=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_STK33910=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_STK33911=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_STK33915=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_TMD4912=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_TMD4907=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_AK09918C=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_LPS22H=1
ccflags-$(CONFIG_R0S_SENSORHUB_SSP) += -DCONFIG_SENSORS_LPS25H=1
