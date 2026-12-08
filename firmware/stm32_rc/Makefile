# RC CM5 controller - STM32F401CC (WeAct Black Pill) firmware
# make            -> build/rc_stm32.elf .hex .bin
# make flash-dfu  -> dfu-util (Black Pill in DFU: hold BOOT0, tap NRST, release BOOT0)
# CUBE points at STM32CubeF4 (HAL + USB device library).

CUBE   ?= $(USERPROFILE)/STM32Cube/Repository/STM32Cube_FW_F4_V1.28.3
PREFIX ?= arm-none-eabi-
CC      = $(PREFIX)gcc
OBJCOPY = $(PREFIX)objcopy
SIZE    = $(PREFIX)size

TARGET = rc_stm32
BUILD  = build

HAL = $(CUBE)/Drivers/STM32F4xx_HAL_Driver
USBD = $(CUBE)/Middlewares/ST/STM32_USB_Device_Library

SRCS = \
  src/main.c src/board.c src/config.c src/adc.c src/battery.c src/inputs.c \
  src/uart_pi.c src/crsf_e77.c src/console.c src/system_stm32f4xx.c \
  src/usb/usbd_conf.c src/usb/usbd_desc.c src/usb/usb_cdc.c \
  ../power_ctrl.c \
  $(HAL)/Src/stm32f4xx_hal.c $(HAL)/Src/stm32f4xx_hal_cortex.c $(HAL)/Src/stm32f4xx_hal_rcc.c \
  $(HAL)/Src/stm32f4xx_hal_gpio.c $(HAL)/Src/stm32f4xx_hal_flash.c $(HAL)/Src/stm32f4xx_hal_flash_ex.c \
  $(HAL)/Src/stm32f4xx_hal_pwr_ex.c $(HAL)/Src/stm32f4xx_hal_pcd.c $(HAL)/Src/stm32f4xx_hal_pcd_ex.c \
  $(HAL)/Src/stm32f4xx_ll_usb.c \
  $(USBD)/Core/Src/usbd_core.c $(USBD)/Core/Src/usbd_ctlreq.c $(USBD)/Core/Src/usbd_ioreq.c \
  $(USBD)/Class/CDC/Src/usbd_cdc.c

ASM = startup_stm32f401xc.s

INC = -Iinc -Isrc/usb -I.. \
  -I$(CUBE)/Drivers/CMSIS/Include -I$(CUBE)/Drivers/CMSIS/Device/ST/STM32F4xx/Include \
  -I$(HAL)/Inc -I$(USBD)/Core/Inc -I$(USBD)/Class/CDC/Inc

MCU  = -mcpu=cortex-m4 -mthumb -mfpu=fpv4-sp-d16 -mfloat-abi=hard
DEFS = -DSTM32F401xC -DUSE_HAL_DRIVER -DHSE_VALUE=25000000U
CFLAGS = $(MCU) $(DEFS) $(INC) -std=gnu11 -Os -g3 -Wall -Wextra -Wno-unused-parameter \
         -ffunction-sections -fdata-sections -fno-common -MMD -MP
LDFLAGS = $(MCU) -TSTM32F401CC.ld --specs=nano.specs --specs=nosys.specs \
          -Wl,--gc-sections -Wl,-Map=$(BUILD)/$(TARGET).map -Wl,--print-memory-usage


OBJS = $(addprefix $(BUILD)/,$(notdir $(SRCS:.c=.o))) $(BUILD)/startup.o
vpath %.c src src/usb .. $(HAL)/Src $(USBD)/Core/Src $(USBD)/Class/CDC/Src

all: $(BUILD)/$(TARGET).elf $(BUILD)/$(TARGET).hex $(BUILD)/$(TARGET).bin

$(BUILD):
	mkdir -p $(BUILD)

$(BUILD)/%.o: %.c Makefile | $(BUILD)
	$(CC) $(CFLAGS) $(if $(findstring STM32Cube,$<),-w,) -c $< -o $@

$(BUILD)/startup.o: $(ASM) | $(BUILD)
	$(CC) $(MCU) -x assembler-with-cpp -c $< -o $@

$(BUILD)/$(TARGET).elf: $(OBJS) STM32F401CC.ld
	$(CC) $(OBJS) $(LDFLAGS) -o $@
	$(SIZE) $@

$(BUILD)/$(TARGET).hex: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O ihex $< $@

# .bin starts at 0x08000000 and includes sector 1 (config) as 0xFF filler, so a .bin flash resets settings.
$(BUILD)/$(TARGET).bin: $(BUILD)/$(TARGET).elf
	$(OBJCOPY) -O binary --gap-fill 0xFF $< $@

flash-dfu: $(BUILD)/$(TARGET).bin
	dfu-util -a 0 -s 0x08000000:leave -D $<

# host unit tests (power state machine, CRSF packing): make test HOSTCC=<path to gcc>
HOSTCC ?= gcc
test:
	mkdir -p $(BUILD)
	$(HOSTCC) -std=c11 -Wall -Wextra -I.. ../test_power.c ../power_ctrl.c -o $(BUILD)/test_power.exe && $(BUILD)/test_power.exe
	$(HOSTCC) -std=c11 -Wall -Wextra -Iinc test/test_crsf.c -o $(BUILD)/test_crsf.exe && $(BUILD)/test_crsf.exe

clean:
	rm -rf $(BUILD)

-include $(OBJS:.o=.d)
.PHONY: all clean flash-dfu test
