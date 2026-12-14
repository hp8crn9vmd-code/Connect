# Copyright (C) 2015-2018 Panasonic Semiconductor Solutions Co., Ltd.

ifneq ($(KERNELRELEASE),)

obj-m = gerda_pcm.o
ccflags-y += -DISC_LINUX \
			 -DGERDA_PCM_KERNEL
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

ccflags-y += -DGERDA_PCM_SOUNDCARD_DEFAULT #DGERDA_PCM_SOUNDCARD_DEFAULT or DGERDA_PCM_SOUNDCARD_CD_4_3_1 or DGERDA_PCM_SOUNDCARD_CD_5_2_1
ccflags-y += -DGERDA_PCM_PCM_NUM_OPTION=0

#GERDA_PCM_DEBUG_OPTION=0: Don't output message for debug. 
#GERDA_PCM_DEBUG_OPTION=1: Outout message for debug.
ccflags-y += -DGERDA_PCM_DEBUG_OPTION=0

else

KERNELDIR = $(BUILDTOP)/linux
PWD      := $(shell pwd)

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
