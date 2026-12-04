#!/usr/bin/make -f
# DPF build for Mohair (driven by the top-level Makefile)

NAME = mohair

FILES_DSP = PluginMohair.cpp MohairEngine.cpp

ifneq ($(NOUI),true)
FILES_UI  = UIMohair.cpp
UI_TYPE   = cairo
endif

include ../../dpf/Makefile.plugins.mk

BUILD_CXX_FLAGS += -Wno-unused-parameter -Wno-unused-variable

TARGETS ?= lv2_sep vst3 clap jack

all: $(TARGETS)
