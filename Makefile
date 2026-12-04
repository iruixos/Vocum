CXX ?= c++
CXXFLAGS ?= -O2
PKG_CONFIG ?= pkg-config
BUILD ?= build
PREFIX ?= /usr
LIBEXECDIR ?= $(PREFIX)/lib/vocum
RCC ?= $(shell $(PKG_CONFIG) --variable=libexecdir Qt6Core)/rcc
KF6_INCLUDEDIR ?= $(shell $(PKG_CONFIG) --variable=prefix KF6WindowSystem)/include/KF6
engine_relative_path = $(shell realpath -ms --relative-to="$(PREFIX)/bin" "$(LIBEXECDIR)/vocum-engine")
compile = $(CXX) $(CPPFLAGS) $(CXXFLAGS) -std=c++20 -fPIC -Wall -Wextra -I.
gui_libs = Qt6Widgets Qt6DBus KF6WindowSystem
gui_sources = ui/main.cpp ui/autostart.cpp ui/brandcredit.cpp ui/instance.cpp ui/theme.cpp
gui_resources = $(BUILD)/qrc_vocum.cpp
engine_libs = Qt6Core libpipewire-0.3 gstreamer-fft-1.0
engine_sources = service/main.cpp audio/routing.cpp engine/denoiser.cpp engine/spectrum.cpp

.PHONY: all install
all: $(BUILD)/vocum $(BUILD)/vocum-engine

$(BUILD):
	mkdir -p "$@"

$(gui_resources): resources/vocum.qrc resources/checkmark.svg | $(BUILD)
	"$(RCC)" --name vocum "$<" -o "$@"

$(BUILD)/vocum: $(gui_sources) $(gui_resources) ui/autostart.hpp ui/brandcredit.hpp ui/instance.hpp ui/theme.hpp | $(BUILD)
	$(compile) -DVOCUM_ENGINE_RELATIVE_PATH='"$(engine_relative_path)"' $(shell $(PKG_CONFIG) --cflags $(gui_libs)) -I"$(KF6_INCLUDEDIR)/KDBusAddons" $(gui_sources) "$(gui_resources)" $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(gui_libs)) -lKF6DBusAddons -o "$@"

$(BUILD)/vocum-engine: $(engine_sources) audio/routing.hpp $(wildcard engine/*.hpp) | $(BUILD)
	$(compile) $(shell $(PKG_CONFIG) --cflags $(engine_libs)) $(engine_sources) $(LDFLAGS) $(shell $(PKG_CONFIG) --libs $(engine_libs)) -ldl -pthread -o "$@"

install: all
	install -Dm755 $(BUILD)/vocum "$(DESTDIR)$(PREFIX)/bin/vocum"
	install -Dm755 $(BUILD)/vocum-engine "$(DESTDIR)$(LIBEXECDIR)/vocum-engine"
	install -Dm644 resources/vocum.desktop "$(DESTDIR)$(PREFIX)/share/applications/vocum.desktop"
	install -Dm644 resources/vocum.svg "$(DESTDIR)$(PREFIX)/share/icons/hicolor/scalable/apps/vocum.svg"
	install -Dm644 README.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/README.md"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/doc/vocum" RELEASE_NOTES_1.0.0.md
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/doc/vocum/resources" resources/vocum-header.png resources/preview.png
	install -Dm644 PROVENANCE.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/PROVENANCE.md"
	install -Dm644 -t "$(DESTDIR)$(PREFIX)/share/licenses/vocum" LICENSE THIRD-PARTY.md COPYING.LGPL-3.0 COPYING.GPL-3.0 resources/PipeWire-COPYING resources/FFTW-header-COPYING
	ln -sf ../../licenses/vocum/LICENSE ../../licenses/vocum/THIRD-PARTY.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/"
	install -Dm644 engine/MODEL.md "$(DESTDIR)$(PREFIX)/share/doc/vocum/engine/MODEL.md"
