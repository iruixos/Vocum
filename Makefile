CXX ?= c++
CXXFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
BUILD ?= build
PREFIX ?= /usr
LIBEXECDIR ?= $(PREFIX)/lib/vocum
VOCUM_VERSION ?= $(shell sed -n 's/^pkgver=//p' PKGBUILD)
readme_header = $(if $(findstring beta,$(VOCUM_VERSION)),resources/readme-header-beta.png,resources/vocum-header.png)
RCC ?= $(shell $(PKG_CONFIG) --variable=libexecdir Qt6Core)/rcc
MOC ?= $(shell $(PKG_CONFIG) --variable=libexecdir Qt6Core)/moc
KF6_INCLUDEDIR ?= $(shell $(PKG_CONFIG) --variable=prefix KF6WindowSystem)/include/KF6
engine_relative_path = $(shell realpath -ms --relative-to="$(PREFIX)/bin" "$(LIBEXECDIR)/vocum-engine")
compile = $(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -fPIC -Wall -Wextra -I.
gui_libs = Qt6Widgets Qt6DBus Qt6Svg KF6WindowSystem
gui_sources = ui/main.cpp ui/autostart.cpp ui/loginportal.cpp ui/brandcredit.cpp ui/art.cpp ui/aero.cpp ui/panel.cpp ui/preferences.cpp ui/instance.cpp ui/theme.cpp ui/updates.cpp ui/update_view.cpp
gui_resources = $(BUILD)/qrc_vocum.cpp
gui_sources += ui/wayland_icons.cpp ui/instruments.cpp
gui_moc = $(BUILD)/moc_loginportal.cpp
engine_libs = Qt6Core libpipewire-0.3 gstreamer-fft-1.0
cadence_sources = engine/cadence.cpp engine/cadence_model.cpp
filter_sources = engine/denoiser.cpp engine/spectrum.cpp engine/temporal.cpp $(cadence_sources)
voice_sources = engine/activity.cpp engine/activity_model.cpp engine/voice.cpp
echo_sources = engine/echo.cpp engine/echo_evidence.cpp engine/echo_model.cpp
engine_sources = service/main.cpp audio/routing.cpp $(echo_sources) $(filter_sources) $(voice_sources)
voice_headers = service/voice_options.hpp engine/voice_settings.hpp

qt_root = $(shell $(PKG_CONFIG) --variable=includedir Qt6Gui)
qt_version = $(shell $(PKG_CONFIG) --modversion Qt6Gui)
qt_private = $(foreach m,QtCore QtGui,-I$(qt_root)/$(m)/$(qt_version) -I$(qt_root)/$(m)/$(qt_version)/$(m))
# Debian 13's KF6 predates ext-background-effect-v1. Only the two AppImages
# shipping this exact Qt build use its matching native surface interface.
ifeq ($(BUNDLED_WAYLAND_BLUR),1)
gui_libs += wayland-client
glass_flags += -DVOCUM_BUNDLED_BLUR -I$(BUILD) $(qt_private)
glass_sources += ui/wayland_blur.cpp $(BUILD)/background-effect.o
endif

# Qt 6.8 cannot send window icons to a Wayland compositor. Use the same
# protocol as DiskLens with matching native headers. New Qt handles it directly.
ifneq ($(filter 6.8.%,$(qt_version)),)
wayland_data := $(shell $(PKG_CONFIG) --variable=pkgdatadir wayland-protocols)
icon_xml := $(wayland_data)/staging/xdg-toplevel-icon/xdg-toplevel-icon-v1.xml
shell_xml := $(wayland_data)/stable/xdg-shell/xdg-shell.xml
ifneq ($(and $(wildcard $(qt_root)/QtGui/$(qt_version)/QtGui/qpa/qplatformnativeinterface.h),$(wildcard $(icon_xml)),$(wildcard $(shell_xml)),$(shell $(PKG_CONFIG) --exists wayland-client wayland-scanner && echo yes)),)
gui_libs += wayland-client
glass_flags += -DVOCUM_WAYLAND_ICONS -I$(BUILD) $(qt_private)
glass_sources += $(BUILD)/xdg-icon.o $(BUILD)/xdg-shell.o
else ifeq ($(PORTABLE),1)
$(error Qt 6.8 portable builds require qt6-base-private-dev, libwayland-dev, libwayland-bin and wayland-protocols)
endif
endif

.PHONY: all install install-docs
all: $(BUILD)/vocum $(BUILD)/vocum-engine

$(BUILD):
	mkdir -p "$@"

$(BUILD)/xdg-icon.h: $(icon_xml) | $(BUILD)
	wayland-scanner client-header "$<" "$@"

$(BUILD)/xdg-icon.c: $(icon_xml) | $(BUILD)
	wayland-scanner private-code "$<" "$@"

$(BUILD)/xdg-shell.c: $(shell_xml) | $(BUILD)
	wayland-scanner private-code "$<" "$@"

$(BUILD)/xdg-icon.o: $(BUILD)/xdg-icon.h
$(BUILD)/xdg-%.o: $(BUILD)/xdg-%.c
	$(CC) $(CFLAGS) -fPIC $(shell $(PKG_CONFIG) --cflags wayland-client) -c "$<" -o "$@"

$(BUILD)/background-effect.h: ui/ext-background-effect-v1.xml | $(BUILD)
	wayland-scanner client-header "$<" "$@"

$(BUILD)/background-effect.c: ui/ext-background-effect-v1.xml | $(BUILD)
	wayland-scanner private-code "$<" "$@"

$(BUILD)/background-effect.o: $(BUILD)/background-effect.c $(BUILD)/background-effect.h
	$(CC) $(CFLAGS) -fPIC $(shell $(PKG_CONFIG) --cflags wayland-client) -c "$<" -o "$@"

$(gui_resources): resources/vocum.qrc resources/skyline.png $(wildcard resources/*.svg) $(wildcard resources/vocum-ribbon*.png) | $(BUILD)
	"$(RCC)" --name vocum "$<" -o "$@"

$(gui_moc): ui/loginportal.hpp | $(BUILD)
	"$(MOC)" "$<" -o "$@"

# Share the widgets, generated resources and portal code with the panel tests.
# The test adapter includes main.cpp with its own main, so link exactly one entry point.
gui_flags := $(glass_flags) $(shell $(PKG_CONFIG) --cflags $(gui_libs)) -I"$(KF6_INCLUDEDIR)/KDBusAddons"
gui_defines = -DVOCUM_VERSION='"$(VOCUM_VERSION)"' -DVOCUM_ENGINE_RELATIVE_PATH='"$(engine_relative_path)"'
gui_generated = $(gui_resources:.cpp=.o) $(gui_moc:.cpp=.o)
gui_objects = $(patsubst %.cpp,$(BUILD)/%.o,$(gui_sources) $(filter %.cpp,$(glass_sources)))
gui_common = $(filter-out $(BUILD)/ui/main.o,$(gui_objects)) $(gui_generated) $(filter %.o,$(glass_sources))

$(BUILD)/ui:
	mkdir -p "$@"

$(BUILD)/ui/wayland_icons.o: $(if $(filter $(BUILD)/xdg-icon.o,$(glass_sources)),$(BUILD)/xdg-icon.h)
$(BUILD)/ui/wayland_blur.o: $(BUILD)/background-effect.h
$(BUILD)/ui/main.o $(BUILD)/test-panel.o: PKGBUILD
$(BUILD)/ui/%.o: ui/%.cpp Makefile | $(BUILD)/ui
	$(compile) $(gui_flags) $(gui_defines) -MMD -MP -c "$<" -o "$@"

$(gui_generated): $(BUILD)/%.o: $(BUILD)/%.cpp Makefile
	$(compile) $(gui_flags) -MMD -MP -c "$<" -o "$@"

$(BUILD)/test-panel.o: tests/panel.cpp Makefile | $(BUILD)
	$(compile) $(gui_flags) $(gui_defines) $(shell $(PKG_CONFIG) --cflags Qt6Test) -MMD -MP -c "$<" -o "$@"

-include $(gui_objects:.o=.d) $(gui_generated:.o=.d) $(BUILD)/test-panel.d

$(BUILD)/vocum: $(BUILD)/ui/main.o $(gui_common)
	$(compile) $^ $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(gui_libs)) -lKF6DBusAddons -o "$@"

$(BUILD)/cadence-verified: engine/quality48.safetensors engine/cadence.sha256 | $(BUILD)
	sha256sum -c engine/cadence.sha256
	touch "$@"

$(BUILD)/vocum-engine: Makefile PKGBUILD $(engine_sources) engine/temporal.f32 $(BUILD)/cadence-verified audio/routing.hpp $(wildcard engine/*.hpp) $(voice_headers) | $(BUILD)
	$(compile) -DVOCUM_VERSION='"$(VOCUM_VERSION)"' $(shell $(PKG_CONFIG) --cflags $(engine_libs)) $(engine_sources) $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(engine_libs)) -ldl -pthread -o "$@"

install: all install-docs
	install -Dm755 $(BUILD)/vocum "$(DESTDIR)$(PREFIX)/bin/vocum"
	install -Dm755 $(BUILD)/vocum-engine "$(DESTDIR)$(LIBEXECDIR)/vocum-engine"
	install -Dm644 resources/vocum.desktop "$(DESTDIR)$(PREFIX)/share/applications/vocum.desktop"
	install -Dm644 resources/vocum.svg "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/vocum.svg"

install-docs:
	install -Dm644 README.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/README.md"
	install -Dm644 UPDATES.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/UPDATES.md"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/doc/vocum" "RELEASE_NOTES_$(VOCUM_VERSION).md"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/doc/vocum/resources" "$(readme_header)" resources/preview*.png
	install -Dm644 PROVENANCE.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/PROVENANCE.md"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/licenses/vocum" LICENSE THIRD-PARTY.md COPYING.LGPL-3.0 COPYING.GPL-3.0 resources/*-COPYING ui/ext-background-effect-v1.xml
	ln -sf ../../licenses/vocum/LICENSE ../../licenses/vocum/THIRD-PARTY.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/doc/vocum/engine" engine/MODEL.md engine/TEMPORAL.md engine/CADENCE.md engine/VOICE.md

# Reference runners never ship with the live microphone engine.
reference_libs = $(shell $(PKG_CONFIG) --cflags --libs gstreamer-fft-1.0)
temporal_sources = engine/training/temporal_reference.cpp engine/spectrum.cpp engine/temporal.cpp
model_inputs = $(wildcard engine/*.hpp) engine/temporal.f32
$(BUILD)/classic-reference: engine/training/reference.cpp engine/spectrum.cpp $(model_inputs) | $(BUILD)
	$(compile) engine/training/reference.cpp engine/spectrum.cpp $(reference_libs) -o "$@"

$(BUILD)/temporal-reference: $(temporal_sources) $(model_inputs) | $(BUILD)
	$(compile) $(temporal_sources) $(reference_libs) -o "$@"

$(BUILD)/cadence-reference: engine/training/cadence_reference.cpp $(cadence_sources) engine/spectrum.cpp engine/temporal.cpp $(model_inputs) $(BUILD)/cadence-verified | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) -o "$@"

$(BUILD)/upstream-reference: engine/training/cadence_reference.cpp $(cadence_sources) $(wildcard engine/*.hpp) $(BUILD)/cadence-verified | $(BUILD)
	$(compile) -DVOCUM_CADENCE_REFERENCE $(filter %.cpp,$^) $(reference_libs) -o "$@"

$(BUILD)/temporal-cuda: $(temporal_sources) $(model_inputs) engine/denoiser.cpp $(cadence_sources) $(BUILD)/cadence-verified | $(BUILD)
	$(compile) -DVOCUM_EVAL_CUDA $(filter %.cpp,$^) $(reference_libs) -ldl -o "$@"

$(BUILD)/activity-inputs $(BUILD)/call-reference: $(BUILD)/cadence-verified
$(BUILD)/activity-inputs: engine/training/activity_inputs.cpp $(filter_sources) engine/activity.cpp $(model_inputs) | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) -ldl -o "$@"

$(BUILD)/echo-inputs: engine/training/echo_inputs.cpp $(echo_sources) $(model_inputs) | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) -o "$@"

$(BUILD)/call-reference: engine/training/call_reference.cpp $(filter_sources) $(echo_sources) $(voice_sources) $(model_inputs) | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) -ldl -o "$@"

$(BUILD)/test-models: tests/models.cpp $(filter_sources) $(model_inputs) $(BUILD)/cadence-verified | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) -ldl -o "$@"

$(BUILD)/test-echo: tests/echo.cpp $(echo_sources) engine/spectrum.cpp $(wildcard engine/*.hpp) | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) -o "$@"

$(BUILD)/test-voice: tests/voice.cpp $(voice_sources) engine/spectrum.cpp $(voice_headers) $(wildcard engine/*.hpp) | $(BUILD)
	$(compile) $(filter %.cpp,$^) $(reference_libs) $(shell $(PKG_CONFIG) --cflags --libs Qt6Core) -o "$@"

.PHONY: test
test: $(BUILD)/test-models $(BUILD)/cadence-reference $(BUILD)/upstream-reference $(BUILD)/call-reference $(BUILD)/test-echo $(BUILD)/test-voice $(BUILD)/test-playout $(BUILD)/temporal-reference $(BUILD)/classic-reference $(BUILD)/test-panel $(BUILD)/vocum-engine
	$(BUILD)/test-echo
	$(BUILD)/test-voice
	$(BUILD)/test-playout
	CUDA_VISIBLE_DEVICES="" $(BUILD)/test-models
	python3 -B tests/cadence.py $(BUILD)
	python3 -B tests/gpus.py $(BUILD)/vocum-engine
	python3 -B tests/panel.py $(BUILD)/test-panel
	python3 -B engine/training/check_filter.py $(BUILD)/temporal-reference --classic $(BUILD)/classic-reference
	python3 -B -m unittest discover -s tests
	python3 -B packaging/appimage/test_apprun.py

$(BUILD)/test-playout: tests/playout.cpp audio/routing.cpp audio/routing.hpp engine/sample.hpp engine/voice_settings.hpp | $(BUILD)
	$(compile) tests/playout.cpp $(shell $(PKG_CONFIG) --cflags --libs libpipewire-0.3) -o "$@"

$(BUILD)/test-panel: $(BUILD)/test-panel.o $(gui_common)
	$(compile) $^ $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(gui_libs) Qt6Test) -lKF6DBusAddons -o "$@"
