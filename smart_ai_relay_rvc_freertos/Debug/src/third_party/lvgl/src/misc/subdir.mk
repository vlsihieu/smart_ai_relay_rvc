################################################################################
# Automatically-generated file. Do not edit!
################################################################################

# Add inputs and outputs from these tool invocations to the build variables 
C_SRCS += \
../src/third_party/lvgl/src/misc/lv_anim.c \
../src/third_party/lvgl/src/misc/lv_anim_timeline.c \
../src/third_party/lvgl/src/misc/lv_area.c \
../src/third_party/lvgl/src/misc/lv_async.c \
../src/third_party/lvgl/src/misc/lv_bidi.c \
../src/third_party/lvgl/src/misc/lv_color.c \
../src/third_party/lvgl/src/misc/lv_fs.c \
../src/third_party/lvgl/src/misc/lv_gc.c \
../src/third_party/lvgl/src/misc/lv_ll.c \
../src/third_party/lvgl/src/misc/lv_log.c \
../src/third_party/lvgl/src/misc/lv_lru.c \
../src/third_party/lvgl/src/misc/lv_math.c \
../src/third_party/lvgl/src/misc/lv_mem.c \
../src/third_party/lvgl/src/misc/lv_printf.c \
../src/third_party/lvgl/src/misc/lv_style.c \
../src/third_party/lvgl/src/misc/lv_style_gen.c \
../src/third_party/lvgl/src/misc/lv_templ.c \
../src/third_party/lvgl/src/misc/lv_timer.c \
../src/third_party/lvgl/src/misc/lv_tlsf.c \
../src/third_party/lvgl/src/misc/lv_txt.c \
../src/third_party/lvgl/src/misc/lv_txt_ap.c \
../src/third_party/lvgl/src/misc/lv_utils.c 

C_DEPS += \
./src/third_party/lvgl/src/misc/lv_anim.d \
./src/third_party/lvgl/src/misc/lv_anim_timeline.d \
./src/third_party/lvgl/src/misc/lv_area.d \
./src/third_party/lvgl/src/misc/lv_async.d \
./src/third_party/lvgl/src/misc/lv_bidi.d \
./src/third_party/lvgl/src/misc/lv_color.d \
./src/third_party/lvgl/src/misc/lv_fs.d \
./src/third_party/lvgl/src/misc/lv_gc.d \
./src/third_party/lvgl/src/misc/lv_ll.d \
./src/third_party/lvgl/src/misc/lv_log.d \
./src/third_party/lvgl/src/misc/lv_lru.d \
./src/third_party/lvgl/src/misc/lv_math.d \
./src/third_party/lvgl/src/misc/lv_mem.d \
./src/third_party/lvgl/src/misc/lv_printf.d \
./src/third_party/lvgl/src/misc/lv_style.d \
./src/third_party/lvgl/src/misc/lv_style_gen.d \
./src/third_party/lvgl/src/misc/lv_templ.d \
./src/third_party/lvgl/src/misc/lv_timer.d \
./src/third_party/lvgl/src/misc/lv_tlsf.d \
./src/third_party/lvgl/src/misc/lv_txt.d \
./src/third_party/lvgl/src/misc/lv_txt_ap.d \
./src/third_party/lvgl/src/misc/lv_utils.d 

OBJS += \
./src/third_party/lvgl/src/misc/lv_anim.o \
./src/third_party/lvgl/src/misc/lv_anim_timeline.o \
./src/third_party/lvgl/src/misc/lv_area.o \
./src/third_party/lvgl/src/misc/lv_async.o \
./src/third_party/lvgl/src/misc/lv_bidi.o \
./src/third_party/lvgl/src/misc/lv_color.o \
./src/third_party/lvgl/src/misc/lv_fs.o \
./src/third_party/lvgl/src/misc/lv_gc.o \
./src/third_party/lvgl/src/misc/lv_ll.o \
./src/third_party/lvgl/src/misc/lv_log.o \
./src/third_party/lvgl/src/misc/lv_lru.o \
./src/third_party/lvgl/src/misc/lv_math.o \
./src/third_party/lvgl/src/misc/lv_mem.o \
./src/third_party/lvgl/src/misc/lv_printf.o \
./src/third_party/lvgl/src/misc/lv_style.o \
./src/third_party/lvgl/src/misc/lv_style_gen.o \
./src/third_party/lvgl/src/misc/lv_templ.o \
./src/third_party/lvgl/src/misc/lv_timer.o \
./src/third_party/lvgl/src/misc/lv_tlsf.o \
./src/third_party/lvgl/src/misc/lv_txt.o \
./src/third_party/lvgl/src/misc/lv_txt_ap.o \
./src/third_party/lvgl/src/misc/lv_utils.o 

SREC += \
spi_ek_ra6m5_ep.srec 

MAP += \
spi_ek_ra6m5_ep.map 


# Each subdirectory must supply rules for building sources it contributes
src/third_party/lvgl/src/misc/%.o: ../src/third_party/lvgl/src/misc/%.c
	$(file > $@.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -D_RENESAS_RA_ -D_RA_CORE=CM33 -D_RA_ORDINAL=1 -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/api" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/inc/instances" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_gen" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg/bsp" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra_cfg/fsp_cfg" -I"." -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/arm/CMSIS_6/CMSIS/Core/Include" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/button" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/camera" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/cjm410" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/ili9341" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/iopin" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/relay" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rs485" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/rtc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/drivers/usb" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/button/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/camera/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/bridge/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/display/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/ra/fsp/src/r_usb_basic/src/driver/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/rs485/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/usb/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/iopin/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/timer/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/resources/fronts" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/applications/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/relay/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/communication/wifi/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/platform/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/services/system/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/ui/core/inc" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party" -I"D:/workspace/spi_ek_ra6m5/spi_ek_ra6m5_ep/e2studio/src/third_party/lvgl" -std=c99 -MMD -MP -MF"$(@:%.o=%.d)" -MT"$@" -c -o "$@" -x c "$<")
	@echo Building file: $< && arm-none-eabi-gcc @"$@.in"

