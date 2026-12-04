# Mohair - Big Muff Pi family emulation
#
# Built with DPF: one codebase -> LV2 (+ modgui), VST3, CLAP and a JACK
# standalone app.  The DSP is the circuit solver in plugins/Mohair/.
#
# Targets:
#   make               build all formats into bin/
#   make NOUI=true     DSP only (build hosts without cairo/X11)
#   make FORMATS=vst3  only the listed formats, colon-separated
#   make install       install the LV2 bundle into $(INSTALL_DIR)
#   make install-all   also VST3, CLAP and the JACK app
#   make test          LV2 C-API test harness (DSP behaviour)
#   make test-ui       drive the real UI under Xvfb (xvfb-run, XTest)
#   make test-modgui   check the modgui in headless Chrome (PIL)
#   make test-clap     CLAP load/process smoke test
#   make test-all      all of the above
#   make brand         regenerate plugins/Mohair/BrandPath.hpp (fontTools)
#   make presets       regenerate plugins/Mohair/Presets.hpp from presets/*.json
#   make screenshot    re-render screenshot.png
#   make modgui        re-render the modgui from the artwork
#   make site          regenerate the website fragment

PLUG    := mohair
BUNDLE  := bin/$(PLUG).lv2
NAME    := Mohair

PREFIX      ?= /usr
INSTALL_DIR ?= $(PREFIX)/lib/lv2
VST3_DIR    ?= $(PREFIX)/lib/vst3
CLAP_DIR    ?= $(PREFIX)/lib/clap
BIN_DIR     ?= $(PREFIX)/bin

TARGETS ?= lv2_sep vst3 clap jack
ifneq ($(FORMATS),)
TARGETS := $(subst :, ,$(FORMATS))
endif
WITH_LV2 := $(if $(filter lv2 lv2_sep,$(TARGETS)),true,false)

TTL_GEN := dpf/utils/lv2_ttl_generator

.PHONY: all plugin ttl brand presets modgui screenshot install install-all test test-clap test-ui test-modgui test-all features clean distclean site site-check

all: ttl

features:
	@echo "features: LV2 (DSP+UI+modgui), VST3, CLAP, JACK standalone"

dpf/Makefile.plugins.mk:
	git submodule update --init --recursive

$(TTL_GEN): dpf/Makefile.plugins.mk
	$(MAKE) -C dpf/utils/lv2-ttl-generator

plugin: dpf/Makefile.plugins.mk
	$(MAKE) -C plugins/Mohair NOUI=$(NOUI) TARGETS="$(TARGETS)"

ifeq ($(WITH_LV2),true)
ttl: plugin $(TTL_GEN)
	EXE_WRAPPER="$(EXE_WRAPPER)" dpf/utils/generate-ttl.sh bin
	sed -i.bak -e 's/lv2:symbol "lv2_in"/lv2:symbol "in"/' \
	           -e 's/lv2:symbol "lv2_out"/lv2:symbol "out"/' $(BUNDLE)/$(PLUG)_dsp.ttl
	rm -f $(BUNDLE)/$(PLUG)_dsp.ttl.bak
	rm -rf $(BUNDLE)/modgui
	cp -r modgui $(BUNDLE)/modgui
	mv $(BUNDLE)/modgui/modgui.ttl $(BUNDLE)/modgui.ttl
else
ttl: plugin
	@echo "TARGETS=$(TARGETS): no LV2 bundle, skipping the TTL/modgui step"
endif

brand:
	python3 tools/gen_brand.py --font Bitcount --text dataforte --ns mh_brand --out BrandPath.hpp

presets:
	python3 tools/gen_presets.py presets/mohair.json plugins/Mohair/Presets.hpp

build/render_modgui: tools/render_modgui.cpp plugins/Mohair/Artwork.hpp
	mkdir -p build
	$(CXX) -O2 -std=c++17 -Wall -o $@ $< $$(pkg-config --cflags --libs cairo)

modgui: build/render_modgui
	build/render_modgui modgui

screenshot: build/render_modgui
	build/render_modgui --preview screenshot.png 1.5

install: ttl
	mkdir -p "$(DESTDIR)$(INSTALL_DIR)"
	rm -rf "$(DESTDIR)$(INSTALL_DIR)/$(PLUG).lv2"
	cp -r $(BUNDLE) "$(DESTDIR)$(INSTALL_DIR)/"

install-all: install
	mkdir -p "$(DESTDIR)$(VST3_DIR)" "$(DESTDIR)$(CLAP_DIR)" "$(DESTDIR)$(BIN_DIR)"
	rm -rf "$(DESTDIR)$(VST3_DIR)/$(PLUG).vst3"
	cp -r bin/$(PLUG).vst3 "$(DESTDIR)$(VST3_DIR)/"
	cp bin/$(PLUG).clap "$(DESTDIR)$(CLAP_DIR)/"
	cp bin/$(PLUG) "$(DESTDIR)$(BIN_DIR)/$(PLUG)"

test: ttl
	mkdir -p build
	$(CC) -O2 -o build/mh_test tests/mh_test.c -ldl -lm
	build/mh_test $(CURDIR)/$(BUNDLE)/$(PLUG)_dsp.so

test-clap: ttl
	mkdir -p build
	$(CC) -O2 -std=c11 -Idpf/distrho/src -o build/clap_check tests/clap_check.c -ldl -lm
	build/clap_check bin/$(PLUG).clap net.dataforte.$(PLUG) 8

# UI coordinates follow Artwork.hpp. Ports: sustain 2, tone 3, volume 4,
# model 5, tonebypass 6, mids 7, wicker 8, lv2_enabled 9.
UI_SHOTS ?= build/ui-shots
test-ui: ttl
	mkdir -p build $(UI_SHOTS)
	$(CC) -O2 -o build/ui_test tests/ui_test.c -ldl -lm -lX11 -lXtst
	xvfb-run -a -s "-screen 0 1400x1600x24" build/ui_test \
	  $(CURDIR)/$(BUNDLE)/$(PLUG)_ui.so http://dataforte.net/plugins/$(PLUG) \
	  $(CURDIR)/$(BUNDLE)/ 300x520 portmap:lv2_enabled=9 \
	  size:300x520 shot:$(UI_SHOTS)/default.png \
	  set:2=8 set:3=7 set:5=2 set:6=1 set:7=1 set:8=2 set:9=0 shot:$(UI_SHOTS)/host-values.png \
	  drag:60,150,-40 expect:2\>9.5 \
	  wheel:150,150,-5 expect:3\<6.5 \
	  dclick:240,150 expect:4=5 \
	  click:150,291.25 expect:5=3 \
	  click:60,410 expect:6=0 \
	  click:150,410 expect:7=2 click:150,410 expect:7=0 \
	  click:240,410 expect:8=0 \
	  click:150,475 expect:9=1 \
	  resize:600x900 size:600x900 shot:$(UI_SHOTS)/600x900.png \
	  program:0,1 shot:$(UI_SHOTS)/preset.png

test-modgui: ttl build/render_modgui
	build/render_modgui --preview build/modgui-ref.png 1.6 > /dev/null
	python3 tests/modgui_check.py modgui build build/modgui-ref.png \
	  sustain=5:0:10 tone=5:0:10 volume=5:0:10 model=1:0:6 \
	  tonebypass=0:0:1 mids=0:0:2 wicker=0:0:2 led=on
	python3 tests/modgui_ports_check.py $(BUNDLE)/$(PLUG)_dsp.ttl modgui/icon.html

test-all: test test-clap test-ui test-modgui

clean:
	$(MAKE) -C plugins/Mohair clean
	rm -rf bin build

distclean: clean
	$(MAKE) -C dpf clean

site: build/render_modgui
	python3 tools/gen_site.py

site-check:
	python3 tools/gen_site.py --check

.PHONY: site site-check
