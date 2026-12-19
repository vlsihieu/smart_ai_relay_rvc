################################################################################
# Automatically-generated file. Do not edit!
################################################################################

-include ../makefile.init

-include makefile.init

RM := rm -rf

# All of the sources participating in the build are defined here
-include sources.mk
-include src/ui/screens/relay/subdir.mk
-include src/ui/screens/qr/subdir.mk
-include src/ui/screens/home/subdir.mk
-include src/services/timer/src/subdir.mk
-include src/services/system/src/subdir.mk
-include src/services/relay/src/subdir.mk
-include src/services/iopin/src/subdir.mk
-include src/services/display/src/subdir.mk
-include src/services/communication/wifi/src/subdir.mk
-include src/services/communication/usb/src/subdir.mk
-include src/services/communication/rs485/src/subdir.mk
-include src/services/communication/bridge/src/subdir.mk
-include src/services/camera/src/subdir.mk
-include src/services/button/src/subdir.mk
-include src/platform/src/subdir.mk
-include src/drivers/usb/subdir.mk
-include src/drivers/rtc/subdir.mk
-include src/drivers/rs485/subdir.mk
-include src/drivers/relay/subdir.mk
-include src/drivers/iopin/subdir.mk
-include src/drivers/ili9341/subdir.mk
-include src/drivers/cjm410/subdir.mk
-include src/drivers/camera/subdir.mk
-include src/drivers/button/subdir.mk
-include src/applications/src/subdir.mk
-include src/SEGGER_RTT/subdir.mk
-include src/subdir.mk
-include ra_gen/subdir.mk
-include ra/fsp/src/r_usb_pcdc/src/subdir.mk
-include ra/fsp/src/r_usb_basic/src/hw/subdir.mk
-include ra/fsp/src/r_usb_basic/src/driver/subdir.mk
-include ra/fsp/src/r_usb_basic/subdir.mk
-include ra/fsp/src/r_spi/subdir.mk
-include ra/fsp/src/r_sci_uart/subdir.mk
-include ra/fsp/src/r_ioport/subdir.mk
-include ra/fsp/src/r_iic_master/subdir.mk
-include ra/fsp/src/r_dtc/subdir.mk
-include ra/fsp/src/bsp/mcu/ra6m5/subdir.mk
-include ra/fsp/src/bsp/mcu/all/subdir.mk
-include ra/fsp/src/bsp/cmsis/Device/RENESAS/Source/subdir.mk
-include subdir.mk
-include objects.mk

ifneq ($(MAKECMDGOALS),clean)
ifneq ($(strip $(JMP_DEPS)),)
-include $(JMP_DEPS)
endif
ifneq ($(strip $(FSY_DEPS)),)
-include $(FSY_DEPS)
endif
ifneq ($(strip $(C_UPPER_DEPS)),)
-include $(C_UPPER_DEPS)
endif
ifneq ($(strip $(SRC_UPPER_DEPS)),)
-include $(SRC_UPPER_DEPS)
endif
ifneq ($(strip $(P_UPPER_DEPS)),)
-include $(P_UPPER_DEPS)
endif
ifneq ($(strip $(S_DEPS)),)
-include $(S_DEPS)
endif
ifneq ($(strip $(PP_UPPER_DEPS)),)
-include $(PP_UPPER_DEPS)
endif
ifneq ($(strip $(P_DEPS)),)
-include $(P_DEPS)
endif
ifneq ($(strip $(FSY_UPPER_DEPS)),)
-include $(FSY_UPPER_DEPS)
endif
ifneq ($(strip $(C_DEPS)),)
-include $(C_DEPS)
endif
ifneq ($(strip $(SRC_DEPS)),)
-include $(SRC_DEPS)
endif
ifneq ($(strip $(JMP_UPPER_DEPS)),)
-include $(JMP_UPPER_DEPS)
endif
ifneq ($(strip $(PP_DEPS)),)
-include $(PP_DEPS)
endif
ifneq ($(strip $(SX_DEPS)),)
-include $(SX_DEPS)
endif
ifneq ($(strip $(ASM_UPPER_DEPS)),)
-include $(ASM_UPPER_DEPS)
endif
ifneq ($(strip $(SX_UPPER_DEPS)),)
-include $(SX_UPPER_DEPS)
endif
ifneq ($(strip $(ASM_DEPS)),)
-include $(ASM_DEPS)
endif
ifneq ($(strip $(S_UPPER_DEPS)),)
-include $(S_UPPER_DEPS)
endif
endif

-include ../makefile.defs

# Add inputs and outputs from these tool invocations to the build variables 
SECONDARY_FLASH += \
spi_ek_ra6m5_ep.hex \

SECONDARY_SIZE += \
spi_ek_ra6m5_ep.siz \


# All Target
all: spi_ek_ra6m5_ep.elf secondary-outputs

# Tool invocations
spi_ek_ra6m5_ep.elf: $(OBJS) $(USER_OBJS) $(LINKER_SCRIPT)
	$(file > spi_ek_ra6m5_ep.elf.in,-mcpu=cortex-m33 -mthumb -mfloat-abi=hard -mfpu=fpv5-sp-d16 -O2 -fmessage-length=0 -fsigned-char -ffunction-sections -fdata-sections -Wunused -Wuninitialized -Wall -Wextra -Wmissing-declarations -Wconversion -Wpointer-arith -Wshadow -Wlogical-op -Waggregate-return -Wfloat-equal -g -T "fsp.ld" -Xlinker --gc-sections -L "D:\\workspace\\spi_ek_ra6m5\\spi_ek_ra6m5_ep\\e2studio/script" -Wl,-Map,"spi_ek_ra6m5_ep.map" --specs=nano.specs --specs=rdimon.specs -o "spi_ek_ra6m5_ep.elf" -Wl,--start-group $(OBJS) $(USER_OBJS) $(LIBS) -Wl,--end-group)
	@echo Building target: $@ && arm-none-eabi-gcc @"spi_ek_ra6m5_ep.elf.in"
spi_ek_ra6m5_ep.hex: spi_ek_ra6m5_ep.elf
	arm-none-eabi-objcopy -O ihex "spi_ek_ra6m5_ep.elf"  "spi_ek_ra6m5_ep.hex"
spi_ek_ra6m5_ep.siz: spi_ek_ra6m5_ep.elf
	arm-none-eabi-size --format=berkeley "spi_ek_ra6m5_ep.elf"
# Other Targets
clean:
	-$(file > clean_file.tmp,  $(JMP_DEPS)  $(FSY_DEPS)  $(C_UPPER_DEPS)  $(SECONDARY_SIZE)  $(SRC_UPPER_DEPS)  $(P_UPPER_DEPS)  $(S_DEPS)  $(PP_UPPER_DEPS)  $(P_DEPS)  $(FSY_UPPER_DEPS)  $(C_DEPS)  $(SRC_DEPS)  $(JMP_UPPER_DEPS)  $(PP_DEPS)  $(SX_DEPS)  $(ASM_UPPER_DEPS)  $(SX_UPPER_DEPS)  $(OBJS)  $(SECONDARY_FLASH)  $(ASM_DEPS)  $(SREC)  $(S_UPPER_DEPS)  $(MAP) )
	-@ xargs -P 2 -s 32000 -t -a clean_file.tmp $(RM)
	-@$(RM) clean_file.tmp
	-$(RM)  spi_ek_ra6m5_ep.elf
	-@echo ' '

secondary-outputs: $(SECONDARY_FLASH) $(SECONDARY_SIZE)

.PHONY: all clean dependents

-include ../makefile.targets
