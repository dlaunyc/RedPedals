TARGET = Seed3Effects
CPP_SOURCES = Seed3Effects.cpp

DAISY_EXAMPLES ?= $(HOME)/Code/DaisyExamples
LIBDAISY_DIR ?= $(DAISY_EXAMPLES)/libDaisy
DAISYSP_DIR ?= $(DAISY_EXAMPLES)/DaisySP

# The preset store needs the program to execute from internal flash.
override APP_TYPE = BOOT_NONE
SYSTEM_FILES_DIR = $(LIBDAISY_DIR)/core
include $(SYSTEM_FILES_DIR)/Makefile
