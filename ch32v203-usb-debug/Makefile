
TARGET := firmware

TARGET_MCU := CH32V203
TARGET_MCU_PACKAGE ?= CH32V203C8T6

CH32FUN ?= $(CURDIR)/third_party/ch32fun/ch32fun

ADDITIONAL_C_FILES := \
    usb_cdc.c \
    $(CH32FUN)/../extralibs/fsusb.c

ifneq ($(HSE_VALUE),)
EXTRA_CFLAGS += -DHSE_VALUE=$(HSE_VALUE)
endif

all: build

include $(CH32FUN)/ch32fun.mk

$(TARGET).elf: firmware.c usb_cdc.c usb_cdc.h usb_config.h funconfig.h

clean: cv_clean
