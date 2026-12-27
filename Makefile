include $(PSL1GHT)/ppu_rules

TITLE     := USB Indirici
APPID     := USBIND001
CONTENTID := UP0001-$(APPID)_00-0000000000000000
ICON0     := $(PS3DEV)/bin/ICON0.PNG
SFOXML    := $(PS3DEV)/bin/sfo.xml

MACHDEP := -mhard-float -fmodulo-sched -ffunction-sections -fdata-sections
CFLAGS  := -O2 -Wall -mcpu=cell $(MACHDEP) -I$(PSL1GHT)/ppu/include -I$(PS3DEV)/portlibs/ppu/include
LDFLAGS := $(MACHDEP) -L$(PSL1GHT)/ppu/lib -L$(PS3DEV)/portlibs/ppu/lib
LIBS    := -lcurl -lpolarssl -lz -lnet -lsysmodule -lsysfs -lrsx -lgcm_sys -lio -lsysutil -lrt -llv2

all: indirici.pkg

indirici.elf: main.c ; $(CC) $(CFLAGS) $< $(LDFLAGS) $(LIBS) -o $@
