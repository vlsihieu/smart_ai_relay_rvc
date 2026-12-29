################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite.c \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_arc.c \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_blend.c \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_line.c \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_rect.c \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_vglite_buf.c \
../src/third_party/lvgl/src/draw/nxp/vglite/lv_vglite_utils.c 

C_DEPS += \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite.d \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_arc.d \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_blend.d \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_line.d \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_rect.d \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_vglite_buf.d \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_vglite_utils.d 

OBJS += \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite.o \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_arc.o \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_blend.o \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_line.o \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_draw_vglite_rect.o \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_vglite_buf.o \
./src/third_party/lvgl/src/draw/nxp/vglite/lv_vglite_utils.o 

SREC += \
spi_ek_ra6m5_ep.srec 

MAP += \
spi_ek_ra6m5_ep.map 


# Each subdirectory must supply rules for building sources it contributes
src/third_party/lvgl/src/draw/nxp/vglite/%.o: ../src/third_party/lvgl/src/draw/nxp/vglite/%.c
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -D_RENESAS_RA_ -D_RA_CORE=CM33 -D_RA_ORDINAL=1 -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/api" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/instances" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_gen" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg/bsp" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg" -I"." -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/arm/CMSIS_6/CMSIS/Core/Include" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/button" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/camera" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/cjm410" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/ili9341" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/iopin" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/relay" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rs485" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rtc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/usb" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/button/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/camera/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/bridge/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/display/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/src/r_usb_basic/src/driver/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/rs485/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/usb/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/iopin/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/timer/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/resources/fronts" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/applications/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/relay/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/wifi/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/platform/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/system/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl" -std=c99 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -c -o "$@" -x c "$<")
	@echo Building file: $< && arm-none-eabi-gcc @"$@.in"

