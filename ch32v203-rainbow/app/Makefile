TARGET := app
TARGET_MCU := CH32V203
TARGET_MCU_PACKAGE ?= CH32V203C8T6

CH32FUN ?= $(CURDIR)/../third_party/ch32fun/ch32fun

USE_HSI ?= 0

ADDITIONAL_C_FILES := pwm_pa3.c ../common/usb_cdc.c $(CH32FUN)/../extralibs/fsusb.c
EXTRA_CFLAGS += -I../common -DUSE_HSI=$(USE_HSI)
ifneq ($(HSE_VALUE),)
EXTRA_CFLAGS += -DHSE_VALUE=$(HSE_VALUE)
endif

LINKER_SCRIPT := $(CURDIR)/app.ld

all: build

include $(CH32FUN)/ch32fun.mk

$(TARGET).elf: funconfig.h ../common/usb_config.h ../common/usb_cdc.h ../common/protocol.h pwm_pa3.h

$(LINKER_SCRIPT): $(CH32FUN)/ch32fun.ld ../tools/patch_ld.py
	$(PREFIX)-gcc -E -P -x c -DTARGET_MCU=$(TARGET_MCU) \
		-DMCU_PACKAGE=$(MCU_PACKAGE) -DTARGET_MCU_LD=$(TARGET_MCU_LD) \
		-DTARGET_MCU_MEMORY_SPLIT=$(TARGET_MCU_MEMORY_SPLIT) \
		$< > $@.tmp
	python3 ../tools/patch_ld.py app $@.tmp $@
	rm -f $@.tmp

clean: cv_clean
	rm -f $(LINKER_SCRIPT)
