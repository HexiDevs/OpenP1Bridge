TARGET := bootloader
TARGET_MCU := CH32V203
TARGET_MCU_PACKAGE ?= CH32V203C8T6

CH32FUN ?= $(CURDIR)/../third_party/ch32fun/ch32fun

APP_MAX ?= 0xC000
USE_HSI ?= 0

ADDITIONAL_C_FILES := ../common/usb_cdc.c $(CH32FUN)/../extralibs/fsusb.c
EXTRA_CFLAGS += -I../common -DBL_APP_MAX=$(APP_MAX) -DUSE_HSI=$(USE_HSI)
ifneq ($(HSE_VALUE),)
EXTRA_CFLAGS += -DHSE_VALUE=$(HSE_VALUE)
endif

LINKER_SCRIPT := $(CURDIR)/bootloader.ld

all: build

include $(CH32FUN)/ch32fun.mk

$(TARGET).elf: funconfig.h ../common/usb_config.h ../common/usb_cdc.h ../common/protocol.h

$(LINKER_SCRIPT): $(CH32FUN)/ch32fun.ld ../tools/patch_ld.py
	$(PREFIX)-gcc -E -P -x c -DTARGET_MCU=$(TARGET_MCU) \
		-DMCU_PACKAGE=$(MCU_PACKAGE) -DTARGET_MCU_LD=$(TARGET_MCU_LD) \
		-DTARGET_MCU_MEMORY_SPLIT=$(TARGET_MCU_MEMORY_SPLIT) \
		$< > $@.tmp
	python3 ../tools/patch_ld.py boot $@.tmp $@
	rm -f $@.tmp

clean: cv_clean
	rm -f $(LINKER_SCRIPT)
