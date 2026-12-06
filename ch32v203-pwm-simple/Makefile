TARGET := firmware
TARGET_MCU := CH32V203
TARGET_MCU_PACKAGE ?= CH32V203C8T6

# Reuse the ch32fun checkout from the advanced project, or override:
#   make CH32FUN=/path/to/ch32fun/ch32fun
CH32FUN ?= $(CURDIR)/../ch32v203-rainbow/third_party/ch32fun/ch32fun

USE_HSI ?= 0
EXTRA_CFLAGS += -DUSE_HSI=$(USE_HSI)
ifneq ($(HSE_VALUE),)
EXTRA_CFLAGS += -DHSE_VALUE=$(HSE_VALUE)
endif

all: build

include $(CH32FUN)/ch32fun.mk

$(TARGET).elf: funconfig.h

clean: cv_clean
