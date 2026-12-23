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
gui_sources = ui/main.cpp ui/autostart.cpp ui/loginportal.cpp ui/brandcredit.cpp ui/art.cpp ui/panel.cpp ui/preferences.cpp ui/instance.cpp ui/theme.cpp ui/updates.cpp ui/update_view.cpp
gui_resources = $(BUILD)/qrc_vocum.cpp
gui_moc = $(BUILD)/moc_loginportal.cpp
engine_libs = Qt6Core libpipewire-0.3 gstreamer-fft-1.0
engine_sources = service/main.cpp audio/routing.cpp engine/echo.cpp engine/denoiser.cpp engine/spectrum.cpp engine/temporal.cpp

.PHONY: all install install-docs
all: $(BUILD)/vocum $(BUILD)/vocum-engine

$(BUILD):
	mkdir -p "$@"

$(gui_resources): resources/vocum.qrc resources/skyline.png $(wildcard resources/*.svg) $(wildcard resources/vocum-ribbon*.png) | $(BUILD)
	"$(RCC)" --name vocum "$<" -o "$@"

$(gui_moc): ui/loginportal.hpp | $(BUILD)
	"$(MOC)" "$<" -o "$@"

$(BUILD)/vocum: Makefile PKGBUILD $(gui_sources) $(gui_resources) $(gui_moc) $(wildcard ui/*.hpp) | $(BUILD)
	$(compile) -DVOCUM_VERSION='"$(VOCUM_VERSION)"' -DVOCUM_ENGINE_RELATIVE_PATH='"$(engine_relative_path)"' $(shell $(PKG_CONFIG) --cflags $(gui_libs)) -I"$(KF6_INCLUDEDIR)/KDBusAddons" $(gui_sources) "$(gui_resources)" "$(gui_moc)" $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(gui_libs)) -lKF6DBusAddons -o "$@"

$(BUILD)/vocum-engine: $(engine_sources) engine/temporal.f32 audio/routing.hpp $(wildcard engine/*.hpp) | $(BUILD)
	$(compile) $(shell $(PKG_CONFIG) --cflags $(engine_libs)) $(engine_sources) $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(engine_libs)) -ldl -pthread -o "$@"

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
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/licenses/vocum" LICENSE THIRD-PARTY.md COPYING.LGPL-3.0 COPYING.GPL-3.0 resources/*-COPYING
	ln -sf ../../licenses/vocum/LICENSE ../../licenses/vocum/THIRD-PARTY.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/doc/vocum/engine" engine/MODEL.md engine/TEMPORAL.md

# Reference runners never ship with the live microphone engine.
reference_libs = $(shell $(PKG_CONFIG) --cflags --libs gstreamer-fft-1.0)
temporal_sources = engine/training/temporal_reference.cpp engine/spectrum.cpp engine/temporal.cpp
model_inputs = $(wildcard engine/*.hpp) engine/temporal.f32
$(BUILD)/classic-reference: engine/training/reference.cpp engine/spectrum.cpp $(model_inputs) | $(BUILD)
	$(compile) engine/training/reference.cpp engine/spectrum.cpp $(reference_libs) -o "$@"

$(BUILD)/temporal-reference: $(temporal_sources) $(model_inputs) | $(BUILD)
	$(compile) $(temporal_sources) $(reference_libs) -o "$@"

$(BUILD)/temporal-cuda: $(temporal_sources) $(model_inputs) engine/denoiser.cpp | $(BUILD)
	$(compile) -DVOCUM_EVAL_CUDA $(temporal_sources) engine/denoiser.cpp $(reference_libs) -ldl -o "$@"

$(BUILD)/test-echo: tests/echo.cpp engine/echo.cpp engine/spectrum.cpp $(wildcard engine/*.hpp) | $(BUILD)
	$(compile) tests/echo.cpp engine/echo.cpp engine/spectrum.cpp $(reference_libs) -o "$@"

.PHONY: test
test: $(BUILD)/test-echo $(BUILD)/test-playout $(BUILD)/temporal-reference $(BUILD)/test-panel
	$(BUILD)/test-echo
	$(BUILD)/test-playout
	python3 -B tests/panel.py $(BUILD)/test-panel
	python3 -B engine/training/check_filter.py $(BUILD)/temporal-reference
	python3 -B -m unittest discover -s tests
	python3 -B packaging/appimage/test_apprun.py

$(BUILD)/test-playout: tests/playout.cpp audio/routing.cpp audio/routing.hpp | $(BUILD)
	$(compile) tests/playout.cpp $(shell $(PKG_CONFIG) --cflags --libs libpipewire-0.3) -o "$@"

$(BUILD)/test-panel: Makefile PKGBUILD tests/panel.cpp $(gui_sources) $(gui_resources) $(gui_moc) $(wildcard ui/*.hpp) | $(BUILD)
	$(compile) -DVOCUM_VERSION='"$(VOCUM_VERSION)"' -DVOCUM_ENGINE_RELATIVE_PATH='"$(engine_relative_path)"' $(shell $(PKG_CONFIG) --cflags $(gui_libs) Qt6Test) -I"$(KF6_INCLUDEDIR)/KDBusAddons" tests/panel.cpp $(filter-out ui/main.cpp,$(gui_sources)) "$(gui_resources)" "$(gui_moc)" $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(gui_libs) Qt6Test) -lKF6DBusAddons -o "$@"
