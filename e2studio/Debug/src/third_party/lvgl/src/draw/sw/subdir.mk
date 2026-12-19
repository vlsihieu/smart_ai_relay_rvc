################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_arc.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_blend.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_dither.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_gradient.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_img.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_layer.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_letter.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_line.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_polygon.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_rect.c \
../src/third_party/lvgl/src/draw/sw/lv_draw_sw_transform.c 

C_DEPS += \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_arc.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_blend.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_dither.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_gradient.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_img.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_layer.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_letter.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_line.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_polygon.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_rect.d \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_transform.d 

OBJS += \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_arc.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_blend.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_dither.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_gradient.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_img.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_layer.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_letter.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_line.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_polygon.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_rect.o \
./src/third_party/lvgl/src/draw/sw/lv_draw_sw_transform.o 

SREC += \
spi_ek_ra6m5_ep.srec 

MAP += \
spi_ek_ra6m5_ep.map 


# Each subdirectory must supply rules for building sources it contributes
src/third_party/lvgl/src/draw/sw/%.o: ../src/third_party/lvgl/src/draw/sw/%.c
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -D_RENESAS_RA_ -D_RA_CORE=CM33 -D_RA_ORDINAL=1 -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/api" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/instances" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_gen" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg/bsp" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg" -I"." -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/arm/CMSIS_6/CMSIS/Core/Include" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/button" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/camera" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/cjm410" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/ili9341" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/iopin" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/relay" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rs485" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rtc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/usb" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/button/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/camera/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/bridge/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/display/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/src/r_usb_basic/src/driver/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/rs485/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/usb/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/iopin/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/timer/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/resources/fronts" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/applications/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/relay/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/wifi/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/platform/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/system/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl" -std=c99 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -c -o "$@" -x c "$<")
	@echo Building file: $< && arm-none-eabi-gcc @"$@.in"

