include $(YAUL_INSTALL_ROOT)/share/build.pre.mk
ifeq ($(NATIVE),1)
SH_PROGRAM:= $(if $(NATIVE_PROGRAM),$(NATIVE_PROGRAM),rygar_native)
SH_SRCS:= main.c engine/machine.c engine/generated/rygar_blocks.c
SH_CFLAGS+= -DRYGAR_NATIVE_LOGIC -I.
ifeq ($(MUSIC),1)
SH_SRCS+= music.c
ifeq ($(CONSOLE),1)
SH_SRCS+= console.c text.c bezel.c settings.c
SH_CFLAGS+= -DRYGAR_CONSOLE_UI
endif
ifeq ($(EFFECTS),1)
SH_SRCS+= effects.c
SH_CFLAGS+= -DRYGAR_EFFECTS
endif
SH_CFLAGS+= -DRYGAR_CD_AUDIO
endif
ifneq ($(wildcard engine/generated/rygar_cold.c),)
SH_SRCS+= engine/generated/rygar_cold.c engine/generated/rygar_dispatch.c
SH_CFLAGS+= -DRYGAR_SPLIT_NATIVE
SH_OBJCOPY+= --remove-section=.rygar_cold
endif
SH_SPECS:= yaul.specs yaul-main.specs rygar.specs
else
SH_PROGRAM:= rygar_video
SH_SRCS:= main.c
endif
SH_CFLAGS+= -Os -fno-lto $(EXTRA_CFLAGS)
SH_LDFLAGS+= -fno-lto
IP_VERSION:= V1.202
IP_RELEASE_DATE:= 20261119
IP_AREAS:= JTUBKAEL
IP_PERIPHERALS:= J
IP_TITLE:= RYGAR SATURN 1.2 TEST3
IP_MASTER_STACK_ADDR:= 0x06100000
IP_SLAVE_STACK_ADDR:= 0x06004000
IP_1ST_READ_ADDR:= 0x06004000
IP_1ST_READ_SIZE:= 0
include $(YAUL_INSTALL_ROOT)/share/build.post.iso-cue.mk
ifeq ($(NATIVE),1)
$(SH_BUILD_PATH)/$(SH_PROGRAM).elf: $(BUILD_ROOT)/resources.ld $(BUILD_ROOT)/rygar.specs $(BUILD_ROOT)/Makefile
endif

ifeq ($(NATIVE),1)
ifneq ($(wildcard engine/generated/rygar_cold.c),)
$(IMAGE_DIRECTORY)/COLD.BIN: $(SH_BUILD_PATH)/$(SH_PROGRAM).elf
	$(ECHO)$(YAUL_INSTALL_ROOT)/bin/$(YAUL_PROG_SH_PREFIX)-objcopy -O binary --only-section=.rygar_cold $< $@
$(SH_OUTPUT_PATH)/$(SH_PROGRAM).iso: $(IMAGE_DIRECTORY)/COLD.BIN
endif
endif
