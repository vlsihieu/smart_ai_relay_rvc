################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/third_party/lvgl/src/core/lv_disp.c \
../src/third_party/lvgl/src/core/lv_event.c \
../src/third_party/lvgl/src/core/lv_group.c \
../src/third_party/lvgl/src/core/lv_indev.c \
../src/third_party/lvgl/src/core/lv_indev_scroll.c \
../src/third_party/lvgl/src/core/lv_obj.c \
../src/third_party/lvgl/src/core/lv_obj_class.c \
../src/third_party/lvgl/src/core/lv_obj_draw.c \
../src/third_party/lvgl/src/core/lv_obj_pos.c \
../src/third_party/lvgl/src/core/lv_obj_scroll.c \
../src/third_party/lvgl/src/core/lv_obj_style.c \
../src/third_party/lvgl/src/core/lv_obj_style_gen.c \
../src/third_party/lvgl/src/core/lv_obj_tree.c \
../src/third_party/lvgl/src/core/lv_refr.c \
../src/third_party/lvgl/src/core/lv_theme.c 

C_DEPS += \
./src/third_party/lvgl/src/core/lv_disp.d \
./src/third_party/lvgl/src/core/lv_event.d \
./src/third_party/lvgl/src/core/lv_group.d \
./src/third_party/lvgl/src/core/lv_indev.d \
./src/third_party/lvgl/src/core/lv_indev_scroll.d \
./src/third_party/lvgl/src/core/lv_obj.d \
./src/third_party/lvgl/src/core/lv_obj_class.d \
./src/third_party/lvgl/src/core/lv_obj_draw.d \
./src/third_party/lvgl/src/core/lv_obj_pos.d \
./src/third_party/lvgl/src/core/lv_obj_scroll.d \
./src/third_party/lvgl/src/core/lv_obj_style.d \
./src/third_party/lvgl/src/core/lv_obj_style_gen.d \
./src/third_party/lvgl/src/core/lv_obj_tree.d \
./src/third_party/lvgl/src/core/lv_refr.d \
./src/third_party/lvgl/src/core/lv_theme.d 

OBJS += \
./src/third_party/lvgl/src/core/lv_disp.o \
./src/third_party/lvgl/src/core/lv_event.o \
./src/third_party/lvgl/src/core/lv_group.o \
./src/third_party/lvgl/src/core/lv_indev.o \
./src/third_party/lvgl/src/core/lv_indev_scroll.o \
./src/third_party/lvgl/src/core/lv_obj.o \
./src/third_party/lvgl/src/core/lv_obj_class.o \
./src/third_party/lvgl/src/core/lv_obj_draw.o \
./src/third_party/lvgl/src/core/lv_obj_pos.o \
./src/third_party/lvgl/src/core/lv_obj_scroll.o \
./src/third_party/lvgl/src/core/lv_obj_style.o \
./src/third_party/lvgl/src/core/lv_obj_style_gen.o \
./src/third_party/lvgl/src/core/lv_obj_tree.o \
./src/third_party/lvgl/src/core/lv_refr.o \
./src/third_party/lvgl/src/core/lv_theme.o 

SREC += \
spi_ek_ra6m5_ep.srec 

MAP += \
spi_ek_ra6m5_ep.map 


# Each subdirectory must supply rules for building sources it contributes
src/third_party/lvgl/src/core/%.o: ../src/third_party/lvgl/src/core/%.c
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -D_RENESAS_RA_ -D_RA_CORE=CM33 -D_RA_ORDINAL=1 -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/api" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/instances" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_gen" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg/bsp" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg" -I"." -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/arm/CMSIS_6/CMSIS/Core/Include" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/button" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/camera" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/cjm410" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/ili9341" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/iopin" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/relay" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rs485" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rtc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/usb" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/button/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/camera/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/bridge/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/display/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/src/r_usb_basic/src/driver/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/rs485/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/usb/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/iopin/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/timer/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/resources/fronts" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/applications/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/relay/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/wifi/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/platform/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/system/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl" -std=c99 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -c -o "$@" -x c "$<")
	@echo Building file: $< && arm-none-eabi-gcc @"$@.in"

