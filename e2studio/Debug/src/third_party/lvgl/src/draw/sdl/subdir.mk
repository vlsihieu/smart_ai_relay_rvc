################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_arc.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_bg.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_composite.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_img.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_label.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_layer.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_line.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_mask.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_polygon.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_rect.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_stack_blur.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_texture_cache.c \
../src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_utils.c 

C_DEPS += \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_arc.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_bg.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_composite.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_img.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_label.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_layer.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_line.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_mask.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_polygon.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_rect.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_stack_blur.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_texture_cache.d \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_utils.d 

OBJS += \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_arc.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_bg.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_composite.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_img.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_label.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_layer.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_line.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_mask.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_polygon.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_rect.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_stack_blur.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_texture_cache.o \
./src/third_party/lvgl/src/draw/sdl/lv_draw_sdl_utils.o 

SREC += \
spi_ek_ra6m5_ep.srec 

MAP += \
spi_ek_ra6m5_ep.map 


# Each subdirectory must supply rules for building sources it contributes
src/third_party/lvgl/src/draw/sdl/%.o: ../src/third_party/lvgl/src/draw/sdl/%.c
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -D_RENESAS_RA_ -D_RA_CORE=CM33 -D_RA_ORDINAL=1 -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/api" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/instances" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_gen" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg/bsp" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg" -I"." -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/arm/CMSIS_6/CMSIS/Core/Include" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/button" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/camera" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/cjm410" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/ili9341" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/iopin" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/relay" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rs485" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rtc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/usb" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/button/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/camera/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/bridge/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/display/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/src/r_usb_basic/src/driver/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/rs485/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/usb/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/iopin/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/timer/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/resources/fronts" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/applications/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/relay/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/wifi/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/platform/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/system/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl" -std=c99 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -c -o "$@" -x c "$<")
	@echo Building file: $< && arm-none-eabi-gcc @"$@.in"

