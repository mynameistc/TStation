EE_BIN = tstation-unpacked.elf
EE_BIN_PACKED = TSTATION.ELF

IRX_NAMES = iomanX fileXio sio2man mcman mcserv padman mmceman ps2dev9 bdm ata_bd ps2fs usbd_mini usbmass_bd_mini bdmfs_fatfs
EE_OBJS = src/main.o src/ui.o src/menu.o src/oplcfg.o src/settings.o src/gfx.o src/text.o src/image.o src/covers.o src/games.o src/pad.o src/launch.o src/system.o \
          build/font_ttf.o build/ps2hdd_irx.o $(IRX_NAMES:%=build/%_irx.o)

# Open PS2 Loader, built into TStation when data/OPNPS2LD.ELF is there (CI builds it)
ifneq ($(wildcard data/OPNPS2LD.ELF),)
EE_OBJS += build/opl_elf.o
EE_CFLAGS += -DEMBED_OPL
endif

EE_INCS += -Isrc -I$(GSKIT)/include -I$(PS2SDK)/ports/include -I$(PS2SDK)/ports/include/freetype2
EE_CFLAGS += -Wno-strict-aliasing -Wno-format-truncation -Wno-unused-value
EE_LDFLAGS += -L$(GSKIT)/lib -L$(PS2SDK)/ports/lib
EE_LIBS = -lgskit_toolkit -lgskit -ldmakit -lfreetype -lpng16 -lturbojpeg -lz -lpad -lfileXio -lpatches -lelf-loader -ldebug -lm

IRX_DIR = $(PS2SDK)/iop/irx

all: $(EE_BIN_PACKED)

$(EE_BIN_PACKED): $(EE_BIN)
	$(EE_STRIP) -o $@ $<

build:
	mkdir -p build

build/font_ttf.c: data/font.ttf | build
	$(PS2SDK)/bin/bin2c $< $@ font_ttf

build/opl_elf.c: data/OPNPS2LD.ELF | build
	$(PS2SDK)/bin/bin2c $< $@ opl_elf

build/ps2hdd_irx.c: $(IRX_DIR)/ps2hdd-bdm.irx | build
	$(PS2SDK)/bin/bin2c $< $@ ps2hdd_irx

build/%_irx.c: $(IRX_DIR)/%.irx | build
	$(PS2SDK)/bin/bin2c $< $@ $*_irx

clean:
	rm -rf build src/*.o $(EE_BIN) $(EE_BIN_PACKED)

include $(PS2SDK)/samples/Makefile.pref
include $(PS2SDK)/samples/Makefile.eeglobal
