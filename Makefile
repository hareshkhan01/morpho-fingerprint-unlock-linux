# Makefile for Morpho MSO 1300-E3 Fingerprint Unlock Utility

CC ?= gcc
CFLAGS ?= -Wall -O2 -fPIC
INCLUDES = -Iinclude -Isrc/libMSOComm/USB -Isrc/libMSOComm/RS232 -Isrc/libMSOComm

LIB_SRCS = \
	src/libMSOComm/USB/Usb_Drv.c \
	src/libMSOComm/RS232/Crc.c \
	src/libMSOComm/RS232/drv_rs232.c \
	src/libMSOComm/RS232/sp_rs232.c \
	src/libMSOComm/MSO_Drv.c \
	src/libMSOComm/log.c \
	src/libMSO/Ilv.c \
	src/libMSO/MSO100.c \
	src/libMSO/MSO_Bio_Enroll.c \
	src/libMSO/MSO_Bio_Identify.c \
	src/libMSO/MSO_Bio_IdentifyMatch.c \
	src/libMSO/MSO_Bio_Verify.c \
	src/libMSO/MSO_Bio_VerifyMatch.c \
	src/libMSO/MSO_BioDB_AddBaseRecord.c \
	src/libMSO/MSO_BioDB_CreateDb.c \
	src/libMSO/MSO_BioDB_DeleteUser.c \
	src/libMSO/MSO_BioDB_DestroyDb.c \
	src/libMSO/MSO_BioDB_EraseDb.c \
	src/libMSO/MSO_BioDB_GetBaseConfig.c \
	src/libMSO/MSO_BioDB_GetPublicListData.c \
	src/libMSO/MSO_Cancel.c \
	src/libMSO/MSO_ConfigUart.c \
	src/libMSO/MSO_GET_DESCRIPTOR.c \
	src/libMSO/MSO_SECU_GetSerialNumber.c \
	src/libMSO/MSO_SetIsoPk.c \
	src/libMSO/MSO_SetPk.c \
	src/libMSO/MSO_SetTkb.c

LIB_OBJS = $(LIB_SRCS:.c=.o)
MAIN_OBJ = src/main.o

LIBS = -lusb -lpthread
TARGET_BIN = bin/mso_unlock

.PHONY: all clean

all: $(TARGET_BIN)

%.o: %.c
	$(CC) $(CFLAGS) $(INCLUDES) -c $< -o $@

$(TARGET_BIN): $(LIB_OBJS) $(MAIN_OBJ)
	@mkdir -p bin
	$(CC) $(CFLAGS) $(INCLUDES) $^ -o $@ $(LIBS)
	@echo ""
	@echo "========================================================="
	@echo " Build Successful! Binary output: bin/mso_unlock"
	@echo "========================================================="

clean:
	rm -f $(LIB_OBJS) $(MAIN_OBJ) bin/mso_unlock
