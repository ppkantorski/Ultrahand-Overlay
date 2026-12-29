##################################################################################
# Makefile for Ultrahand Overlay
# Author: ppkantorski
# Description:
#   This Makefile is used to build the Ultrahand Overlay homebrew application for
#   Nintendo Switch.
#
#   For more details and usage instructions, please refer to the project's
#   documentation and README.md.
#
#   GitHub Repository: https://github.com/ppkantorski/Ultrahand-Overlay
#
# Licensed under GPLv2
# Copyright (c) 2023-2026 ppkantorski
##################################################################################

#---------------------------------------------------------------------------------
.SUFFIXES:
#---------------------------------------------------------------------------------


ifeq ($(strip $(DEVKITPRO)),)
$(error "Please set DEVKITPRO in your environment. export DEVKITPRO=<path to>/devkitpro")
endif

TOPDIR ?= $(CURDIR)

# make / make nx: Switch 1. make ounce: Switch 2 (libounce, loaded by kaiHEN's
# nx-ovlloader). Add sdout for the zipped SD card layout, clean to clean.
include ${TOPDIR}/lib/libultrahand/ultrahand_rules.mk


#---------------------------------------------------------------------------------
# TARGET is the name of the output
# BUILD is the directory where object files & intermediate files will be placed
# SOURCES is a list of directories containing source code
# DATA is a list of directories containing data files
# INCLUDES is a list of directories containing header files
# ROMFS is the directory containing data to be added to RomFS, relative to the Makefile (Optional)
#
# NO_ICON: if set to anything, do not use icon.
# NO_NACP: if set to anything, no .nacp file is generated.
# APP_TITLE is the name of the app stored in the .nacp file (Optional)
# APP_AUTHOR is the author of the app stored in the .nacp file (Optional)
# APP_VERSION is the version of the app stored in the .nacp file (Optional)
# APP_TITLEID is the titleID of the app stored in the .nacp file (Optional)
# ICON is the filename of the icon (.jpg), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#	 - <Project name>.jpg
#	 - icon.jpg
#	 - <libnx folder>/default_icon.jpg
#
# CONFIG_JSON is the filename of the NPDM config file (.json), relative to the project folder.
#   If not set, it attempts to use one of the following (in this order):
#	 - <Project name>.json
#	 - config.json
#   If a JSON file is provided or autodetected, an ExeFS PFS0 (.nsp) is built instead
#   of a homebrew executable (.nro). This is intended to be used for sysmodules.
#   NACP building is skipped as well. #lib/Atmosphere-libs/libexosphere/source/pmic
#---------------------------------------------------------------------------------
APP_TITLE	:= Ultrahand
APP_AUTHOR	:= ppkantorski
APP_VERSION	:= 2.7.0
TARGET		:= ovlmenu
BUILD		:= build
SOURCES		:= source common
INCLUDES	:= source common include
NO_ICON		:= 1

# This location should reflect where you place the libultrahand directory (lib can vary between projects).
include ${TOPDIR}/lib/libultrahand/ultrahand.mk


#---------------------------------------------------------------------------------
# options for code generation
#---------------------------------------------------------------------------------
ARCH := -march=armv8-a+simd+crc+crypto -mtune=cortex-a57 -mtp=soft -fPIE

CFLAGS := -g -Wall -Os -ffunction-sections -fdata-sections -flto \
          -fuse-linker-plugin -fomit-frame-pointer -finline-small-functions \
          -fno-strict-aliasing -frename-registers -falign-functions=16 \
          $(ARCH) $(DEFINES)

CFLAGS += $(INCLUDE) -D__SWITCH__ -DAPP_VERSION="\"$(APP_VERSION)\"" -D_FORTIFY_SOURCE=2


#---------------------------------------------------------------------------------
# options for libultrahand
#---------------------------------------------------------------------------------
# For compiling Ultrahand Overlay only
CFLAGS += -DIS_LAUNCHER_DIRECTIVE=1

# Enable Widget
CFLAGS += -DUSING_WIDGET_DIRECTIVE=1

# Enable Logging
CFLAGS += -DUSING_LOGGING_DIRECTIVE=1

# FPS Indicator (for debugging)
#CFLAGS += -DUSING_FPS_INDICATOR_DIRECTIVE=1

# Live logging: live_logging.log (startup, frame-time and wallpaper lines; config.ini live_logging=1).
# Test builds only: leave commented for release builds.
#CFLAGS += -DUSING_LIVE_LOGGING_DIRECTIVE=1

# Targeted speed optimizations
#CFLAGS += -DTESLA_TARGETED_SPEED

# Exception wrap utilization (for smaller compilation size)
CFLAGS += -DUSE_EXCEPTION_WRAP=1

# Switch 2: downloads use devkitPro's Switch 1 curl and mbedtls (switch2_rules keeps the
# Switch 1 portlibs on the path; they use only the C library and libnx's sockets, which
# libounce has). NO_DOWNLOADS=1 builds without them (downloads then fail at once).
ifeq ($(SWITCH2),1)
ifeq ($(NO_DOWNLOADS),1)
CFLAGS += -DULTRAHAND_NO_CURL=1
endif
endif

# Requires USE_EXCEPTION_WRAP and inclusion of exception_wrap.hpp in main
LDFLAGS += -Wl,-wrap,__cxa_throw \
           -Wl,-wrap,_Unwind_Resume \
           -Wl,-wrap,__gxx_personality_v0


#---------------------------------------------------------------------------------


CXXFLAGS := $(CFLAGS) -std=c++23 -Wno-dangling-else -ffast-math -fno-finite-math-only -fno-unwind-tables -fno-asynchronous-unwind-tables 

ASFLAGS := $(ARCH)
LDFLAGS += -specs=$(DEVKITPRO)/libnx/switch.specs $(ARCH) -Wl,-Map,$(notdir $*.map)

# Essential libraries for Ultrahand Overlay
LIBS := -lcurl -lz -lminizip -lmbedtls -lmbedx509 -lmbedcrypto -lnx

CXXFLAGS += -fno-exceptions -ffunction-sections -fdata-sections -fno-rtti
LDFLAGS += -Wl,--as-needed -Wl,--gc-sections



# Parallel LTRANS jobs, one per CPU (ultrahand_rules.mk also runs make with -j for them)
CXXFLAGS += -flto=$(ULTRA_NPROC)
LDFLAGS  += -flto=$(ULTRA_NPROC)


# Add -z notext to LDFLAGS to allow dynamic relocations in read-only segments
#LDFLAGS += -z notext

# For Ensuring Parallel LTRANS Jobs w/ Clang, make -j6
#CXXFLAGS += -flto -flto-jobs=6
#LDFLAGS += -flto-jobs=6

# Switch 2: swaps ARCH, specs and -lnx for libounce's (libounce_core: libounce without
# mimalloc, whose fixed costs do not fit the few MB an overlay has), and turns on the VI2
# backend, which draws the overlay in place of vi.
include ${TOPDIR}/lib/libultrahand/ultrahand_switch2.mk
ifeq ($(SWITCH2),1)
ifeq ($(NO_DOWNLOADS),1)
LIBS := $(filter-out -lcurl -lmbedtls -lmbedx509 -lmbedcrypto,$(LIBS))
endif
# Switch 1's hekate / reboot-to-payload code is left out (its callers are Switch 1 only).
EXCLUDE_SOURCES := ams_bpc.c payload.cpp reboot_to_payload.c rtc_r2p.cpp util.cpp
endif

#---------------------------------------------------------------------------------
# list of directories containing libraries, this must be the top level containing
# include and lib
#---------------------------------------------------------------------------------
LIBDIRS := $(PORTLIBS) $(LIBNX)


# Copied into out/ next to the overlay (files:folder on the SD card, as sdout.py lays them out)
OUT_FILES := lang/*.json:config/ultrahand/lang \
             themes/*.ini:config/ultrahand/themes \
             sounds/*.wav:config/ultrahand/sounds \
             .sounds/*.zip:config/ultrahand/.sounds \
             wallpapers/*.rgba:config/ultrahand/wallpapers
# Switch 1 only: the updater payload and the master volume patches
ifneq ($(SWITCH2),1)
OUT_FILES += payloads/*.bin:config/ultrahand/payloads \
             common/audio_mastervolume/*.ips:atmosphere/exefs_patches/audio_mastervolume \
             assets/ppkantorski-[12].rgba:config/ultrahand/assets
else
# Switch 2: the pictures at twice the size (HiDPI), under the same names
OUT_FILES += assets/ppkantorski-1-2x.rgba:config/ultrahand/assets:ppkantorski-1.rgba \
             assets/ppkantorski-2-2x.rgba:config/ultrahand/assets:ppkantorski-2.rgba
endif


#---------------------------------------------------------------------------------
# The build itself, and the nx / ounce / dist / sdout / clean targets
#---------------------------------------------------------------------------------
include ${TOPDIR}/lib/libultrahand/ultrahand_overlay.mk
