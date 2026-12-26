pkgname=vocum
pkgver=1.3.0beta10
pkgrel=1
pkgdesc="Local CPU and CUDA microphone noise suppression for PipeWire"
arch=('x86_64')
license=('MIT')
depends=('qt6-base' 'qt6-svg' 'kdbusaddons' 'kwindowsystem' 'gst-plugins-base-libs' 'pipewire' 'pipewire-audio' 'wireplumber')
optdepends=('nvidia-utils: CUDA for Temporal, Classic and accelerated Cadence' 'pipewire-pulse: use the virtual microphone in PulseAudio applications')
makedepends=('pkgconf' 'gcc' 'make')
source=('vocum-src.tar')
# build.sh fills in the checksum of the self-contained local sources.
sha256sums=('SKIP')
options=('!debug')

build() {
    cd "$srcdir/vocum"
    # Distribute one x86-64 binary across CachyOS machines with different CPUs.
    make CXXFLAGS="$CXXFLAGS -march=x86-64 -mtune=generic"
}

package() {
    cd "$srcdir/vocum"
    make DESTDIR="$pkgdir" install
}
