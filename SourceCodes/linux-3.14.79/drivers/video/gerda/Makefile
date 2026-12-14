# Copyright (C) 2017-2018 Panasonic Semiconductor Solutions Co., Ltd.

ifneq ($(KERNELRELEASE),)

obj-m	= gerdafb.o

ifeq ($(isc),)
	ccflags-y += -I$(PWD)/isc
else
	ccflags-y += -I$(isc)
endif
ifeq ($(icc),)
	ccflags-y += -I$(PWD)/icc
else
	ccflags-y += -I$(icc)
endif

else

KERNELDIR = $(BUILDTOP)/linux

PWD	:= $(shell pwd)

default:
ifneq ($(isc),)
	@echo "\033[1;33mNOTICE: refer to external isc header\n  $(isc)\033[0;39m"
endif
ifneq ($(icc),)
	@echo "\033[1;33mNOTICE: refer to external icc header\n  $(icc)\033[0;39m"
endif
	$(MAKE) -C $(KERNELDIR) M=$(PWD) modules

clean:
	$(MAKE) -C $(KERNELDIR) M=$(PWD) clean 

install:
	sudo -E $(MAKE) INSTALL_MOD_PATH=$(ROOTFS) -C $(KERNELDIR) M=$(PWD) modules_install

endif
