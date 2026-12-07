################################################################################
######################### User configurable parameters #########################
# filename extensions
CEXTS:=c
ASMEXTS:=s S
CXXEXTS:=cpp c++ cc

# probably shouldn't modify these, but you may need them below
ROOT=.
FWDIR:=$(ROOT)/firmware

# Zielroboter: make ROBOT=stacker | make ROBOT=runner (kein Standardwert, damit nie versehentlich der falsche gebaut wird)
# Ausnahme je Rechner (F-17, ADR-003 Nachtrag): robot.local.mk (nicht im Repo) mit "ROBOT ?= stacker" bzw. runner, damit der
# PROS-Knopf "Build & Upload" geht. Ohne die Datei bleibt alles wie oben.
FB_LOCAL_MK?=$(ROOT)/robot.local.mk
-include $(FB_LOCAL_MK)
ROBOT?=
ifneq ($(MAKECMDGOALS),clean)
  ifeq ($(filter $(ROBOT),stacker runner),)
    $(error ROBOT muss stacker oder runner sein, z. B. make ROBOT=stacker)
  endif
endif

# Je Roboter eigene Objekt- und Abhaengigkeitsverzeichnisse, sonst wuerden Objekte des anderen Roboters wiederverwendet.
BINDIR=$(ROOT)/bin/$(ROBOT)
DEPDIR:=.d/$(ROBOT)
SRCDIR=$(ROOT)/src
INCDIR=$(ROOT)/include

WARNFLAGS+=
ROBOT_DEFINE:=$(if $(filter stacker,$(ROBOT)),FROSTBYTE_ROBOT_STACKER,FROSTBYTE_ROBOT_RUNNER)
# -iquote$(ROOT): config/ liegt ausserhalb von include/
EXTRA_CFLAGS=-D$(ROBOT_DEFINE)
# Release-Stand (L-03, docs/release.md): Version aus version.txt, kurzer Commit-Hash, dirty bei ungesicherten Aenderungen.
# Ohne git bleibt der Commit leer (Anzeige "-"). Die Defines aendern keine Quelldatei; damit main.cpp bei neuem Commit oder
# dirty-Wechsel trotzdem neu uebersetzt wird, haengt sein Objekt an einer Stempeldatei, deren Name Version, Commit und dirty enthaelt.
FB_VERSION:=$(strip $(shell cat version.txt 2>/dev/null))
FB_COMMIT:=$(strip $(shell git rev-parse --short HEAD 2>/dev/null))
FB_DIRTY:=$(if $(strip $(shell git status --porcelain --untracked-files=no 2>/dev/null)),1,0)
BUILD_DEFINES=-DFB_VERSION='"$(FB_VERSION)"' -DFB_COMMIT='"$(FB_COMMIT)"' -DFB_DIRTY=$(FB_DIRTY)
FB_STAMP:=$(BINDIR)/build_info.$(FB_VERSION)_$(FB_COMMIT)_$(FB_DIRTY).stamp
ifneq ($(filter stacker runner,$(ROBOT)),)
$(BINDIR)/main.cpp.o: $(FB_STAMP)
$(FB_STAMP):
	@mkdir -p $(BINDIR) && rm -f $(BINDIR)/build_info.*.stamp && touch $@
endif
EXTRA_CXXFLAGS=-D$(ROBOT_DEFINE) $(BUILD_DEFINES) -iquote$(ROOT) -iquote$(ROOT)/lib

# Set to 1 to enable hot/cold linking
# Frostbyte: 0, weil pros upload die Ausgabe-Pfade aus project.pros liest und BINDIR je Roboter verschieden ist (ADR-003)
USE_PACKAGE:=0

# Add libraries you do not wish to include in the cold image here
# EXCLUDE_COLD_LIBRARIES:= $(FWDIR)/your_library.a
EXCLUDE_COLD_LIBRARIES:= 

# Set this to 1 to add additional rules to compile your project as a PROS library template
IS_LIBRARY:=0
# TODO: CHANGE THIS! 
# Be sure that your header files are in the include directory inside of a folder with the
# same name as what you set LIBNAME to below.
LIBNAME:=libbest
VERSION:=1.0.0
# EXCLUDE_SRC_FROM_LIB= $(SRCDIR)/unpublishedfile.c
# this line excludes opcontrol.c and similar files
EXCLUDE_SRC_FROM_LIB+=$(foreach file, $(SRCDIR)/main,$(foreach cext,$(CEXTS),$(file).$(cext)) $(foreach cxxext,$(CXXEXTS),$(file).$(cxxext)))

# files that get distributed to every user (beyond your source archive) - add
# whatever files you want here. This line is configured to add all header files
# that are in the directory include/LIBNAME
TEMPLATE_FILES=$(INCDIR)/$(LIBNAME)/*.h $(INCDIR)/$(LIBNAME)/*.hpp

.DEFAULT_GOAL=quick

################################################################################
################################################################################
########## Nothing below this line should be edited by typical users ###########
-include ./common.mk

# F-18 (ADR-003 Nachtrag): Beim Monolith-Link holt der Linker sonst nichts aus liblvgl.a, weil die Verweise schwach sind bzw.
# libpros.a schwache Platzhalter liefert; das Display bliebe ohne Fehlermeldung schwarz. Darum liblvgl ganz einbinden.
LNK_FLAGS:=--whole-archive $(FWDIR)/liblvgl.a --no-whole-archive $(LNK_FLAGS)
# Neu binden, wenn sich die Binde-Schalter oben aendern (F-18)
$(MONOLITH_ELF): $(ROOT)/Makefile

# F-17: pros upload sucht bin/monolith.bin (project.pros). Nur mit robot.local.mk wird der gebaute Roboter dorthin kopiert,
# und zwar bei jedem Bau: sonst bliebe nach einem Roboterwechsel ohne Quellaenderung der andere liegen.
ifneq ($(wildcard $(FB_LOCAL_MK)),)
.PHONY: fb-upload-copy
quick all: fb-upload-copy
fb-upload-copy: $(MONOLITH_BIN)
	@cp $(MONOLITH_BIN) $(ROOT)/bin/monolith.bin
	@echo "bin/monolith.bin = $(ROBOT)"
clean::
	-$(VV)rm -f $(ROOT)/bin/monolith.bin
endif
