################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/applications/src/r_app_bridge.c \
../src/applications/src/r_app_btn.c \
../src/applications/src/r_app_camera.c \
../src/applications/src/r_app_controller.c \
../src/applications/src/r_app_display.c \
../src/applications/src/r_app_engine.c \
../src/applications/src/r_app_genie.c \
../src/applications/src/r_app_iopin.c \
../src/applications/src/r_app_main.c \
../src/applications/src/r_app_relay.c \
../src/applications/src/r_app_rs485.c \
../src/applications/src/r_app_rtc.c \
../src/applications/src/r_app_runtime.c \
../src/applications/src/r_app_selftest.c \
../src/applications/src/r_app_state_machine.c \
../src/applications/src/r_app_storage.c \
../src/applications/src/r_app_usb.c \
../src/applications/src/r_app_wifi.c \
../src/applications/src/r_demo_app.c \
../src/applications/src/r_demo_button.c \
../src/applications/src/r_demo_camera.c \
../src/applications/src/r_demo_display.c \
../src/applications/src/r_demo_iopin.c \
../src/applications/src/r_demo_lcdtest.c \
../src/applications/src/r_demo_relay.c \
../src/applications/src/r_demo_rs485.c \
../src/applications/src/r_demo_rtc.c \
../src/applications/src/r_demo_ui.c \
../src/applications/src/r_demo_usb.c \
../src/applications/src/r_demo_wifi.c \
../src/applications/src/r_genie_protocol.c \
../src/applications/src/r_ui_adapter.c \
../src/applications/src/r_ui_icons.c 

C_DEPS += \
./src/applications/src/r_app_bridge.d \
./src/applications/src/r_app_btn.d \
./src/applications/src/r_app_camera.d \
./src/applications/src/r_app_controller.d \
./src/applications/src/r_app_display.d \
./src/applications/src/r_app_engine.d \
./src/applications/src/r_app_genie.d \
./src/applications/src/r_app_iopin.d \
./src/applications/src/r_app_main.d \
./src/applications/src/r_app_relay.d \
./src/applications/src/r_app_rs485.d \
./src/applications/src/r_app_rtc.d \
./src/applications/src/r_app_runtime.d \
./src/applications/src/r_app_selftest.d \
./src/applications/src/r_app_state_machine.d \
./src/applications/src/r_app_storage.d \
./src/applications/src/r_app_usb.d \
./src/applications/src/r_app_wifi.d \
./src/applications/src/r_demo_app.d \
./src/applications/src/r_demo_button.d \
./src/applications/src/r_demo_camera.d \
./src/applications/src/r_demo_display.d \
./src/applications/src/r_demo_iopin.d \
./src/applications/src/r_demo_lcdtest.d \
./src/applications/src/r_demo_relay.d \
./src/applications/src/r_demo_rs485.d \
./src/applications/src/r_demo_rtc.d \
./src/applications/src/r_demo_ui.d \
./src/applications/src/r_demo_usb.d \
./src/applications/src/r_demo_wifi.d \
./src/applications/src/r_genie_protocol.d \
./src/applications/src/r_ui_adapter.d \
./src/applications/src/r_ui_icons.d 

OBJS += \
./src/applications/src/r_app_bridge.o \
./src/applications/src/r_app_btn.o \
./src/applications/src/r_app_camera.o \
./src/applications/src/r_app_controller.o \
./src/applications/src/r_app_display.o \
./src/applications/src/r_app_engine.o \
./src/applications/src/r_app_genie.o \
./src/applications/src/r_app_iopin.o \
./src/applications/src/r_app_main.o \
./src/applications/src/r_app_relay.o \
./src/applications/src/r_app_rs485.o \
./src/applications/src/r_app_rtc.o \
./src/applications/src/r_app_runtime.o \
./src/applications/src/r_app_selftest.o \
./src/applications/src/r_app_state_machine.o \
./src/applications/src/r_app_storage.o \
./src/applications/src/r_app_usb.o \
./src/applications/src/r_app_wifi.o \
./src/applications/src/r_demo_app.o \
./src/applications/src/r_demo_button.o \
./src/applications/src/r_demo_camera.o \
./src/applications/src/r_demo_display.o \
./src/applications/src/r_demo_iopin.o \
./src/applications/src/r_demo_lcdtest.o \
./src/applications/src/r_demo_relay.o \
./src/applications/src/r_demo_rs485.o \
./src/applications/src/r_demo_rtc.o \
./src/applications/src/r_demo_ui.o \
./src/applications/src/r_demo_usb.o \
./src/applications/src/r_demo_wifi.o \
./src/applications/src/r_genie_protocol.o \
./src/applications/src/r_ui_adapter.o \
./src/applications/src/r_ui_icons.o 

SREC += \
spi_ek_ra6m5_ep.srec 

MAP += \
spi_ek_ra6m5_ep.map 


# Each subdirectory must supply rules for building sources it contributes
src/applications/src/%.o: ../src/applications/src/%.c
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -D_RENESAS_RA_ -D_RA_CORE=CM33 -D_RA_ORDINAL=1 -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/api" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/instances" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_gen" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg/bsp" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg" -I"." -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/arm/CMSIS_6/CMSIS/Core/Include" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/button" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/camera" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/cjm410" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/ili9341" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/iopin" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/relay" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rs485" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rtc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/usb" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/button/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/camera/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/bridge/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/display/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/src/r_usb_basic/src/driver/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/rs485/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/usb/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/iopin/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/timer/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/resources/fronts" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/applications/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/relay/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/wifi/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/platform/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/system/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl" -std=c99 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -c -o "$@" -x c "$<")
	@echo Building file: $< && arm-none-eabi-gcc @"$@.in"

