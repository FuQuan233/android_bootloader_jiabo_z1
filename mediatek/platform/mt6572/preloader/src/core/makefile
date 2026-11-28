###################################################################
# flag
###################################################################

MOD_SRC  = 
MOD_OBJ  = $(D_ROOT)/out

###################################################################
# source files
# - add your file here !!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!!
###################################################################

MOD_SRC  := \
	addr_trans.c \
	blkdev.c \
	div0.c \
	download.c \
	download_legacy.c \
	download_legacy_utils.c \
	eabi_uldivmod.s \
	eabi_idiv.s \
	eabi.s \
	handshake_uart.c \
	handshake_usb.c \
	main.c \
	part.c \
	print.c \
	stdlib.c \
	string.c

ifeq ($(J72_Z1_GPT),1)
VPATH += $(MTK_ROOT_PLATFORM)/gpt
MOD_SRC += gpt.c
endif
###################################################################
# target
###################################################################

include $(COMMON_FILE_MK)
