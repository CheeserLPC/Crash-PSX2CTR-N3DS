# Crash Bandicoot (PS1 -> New 3DS) Makefile using PSX2CTR submodule.
#
# Supports both the N3DS 3-way split build (BUILD_MODE=runner | payload | hooks)
# and standalone monolithic builds (BUILD_MODE=monolithic, default).
#
# Copyrighted inputs/outputs (discs/, assets/, src/, build-3ds/) live outside
# git in TESTING_DIR (override with `make TESTING_DIR=.` for an in-tree
# git-ignored workspace).
TESTING_DIR     ?= ../Crash-PSX2CTR-Testing
SDK_DIR         ?= external/PSX2CTR
BUILD_MODE      ?= monolithic

TARGET_NAME     := crash
APP_TITLE       := Crash Bandicoot
APP_DESCRIPTION := A PSX2CTR Crash Bandicoot Static Recompilation
APP_AUTHOR      := CheeserLPC

GAME_HOOKS      := game_hooks.c
FAST_R32_UNITS  := recomp_00 recomp_01 recomp_02 recomp_03 recomp_04 recomp_05 recomp_06 recomp_07 recomp_10 recomp_11 recomp_12 recomp_13
ifeq ($(BUILD_MODE),monolithic)
GAME_LDFLAGS    += -Wl,--wrap=sub_80016E5C
endif
BUILD_DIR       ?= $(TESTING_DIR)/build-3ds
RECOMP_DIR      ?= $(TESTING_DIR)/src/recomp
OVL_DIR         ?= $(TESTING_DIR)/src/recomp/overlays
EXE_SRC         ?= $(TESTING_DIR)/assets/disc1/SCUS_949.00

include $(SDK_DIR)/platform/3ds/core.mk
