Name:           vocum
Version:        1.3.0
Release:        1%{?dist}
Summary:        Local CPU and CUDA microphone noise suppression for PipeWire
License:        MIT
URL:            https://vocum.app/
# RPM previews sort below stable (e.g. 1.3.0~beta16). Keep the original
# upstream version in the tarball, executable, notes and AppImage metadata.
%global vocum_version %(echo '%{version}' | sed 's/~beta/beta/')
Source0:        %{name}-%{vocum_version}.tar.gz
ExclusiveArch:  x86_64

BuildRequires:  gcc-c++
BuildRequires:  make
BuildRequires:  pkgconf-pkg-config
BuildRequires:  desktop-file-utils
BuildRequires:  pkgconfig(Qt6Widgets)
BuildRequires:  pkgconfig(Qt6DBus)
BuildRequires:  pkgconfig(Qt6Svg)
BuildRequires:  kf6-kdbusaddons-devel
BuildRequires:  pkgconfig(KF6WindowSystem)
BuildRequires:  pkgconfig(gstreamer-fft-1.0)
BuildRequires:  pkgconfig(libpipewire-0.3)

# The GUI loads the SVG image and icon engine plugins at runtime.
Requires:       qt6-qtsvg
Requires:       pipewire
Requires:       wireplumber

%description
Vocum filters microphone noise locally and publishes the result as a
PipeWire microphone. Choose Orbit or Dock, customise the theme and monitor
filtered audio through headphones. Vocum can start at login. Cadence runs on the CPU.
Temporal requires the NVIDIA CUDA driver.

%prep
%autosetup -n %{name}-%{vocum_version}

%build
%set_build_flags
%make_build VOCUM_VERSION=%{vocum_version} PREFIX=%{_prefix} LIBEXECDIR=%{_libexecdir}/%{name}

%install
%make_install VOCUM_VERSION=%{vocum_version} PREFIX=%{_prefix} LIBEXECDIR=%{_libexecdir}/%{name}

%check
desktop-file-validate %{buildroot}%{_datadir}/applications/vocum.desktop
test -x %{buildroot}%{_libexecdir}/%{name}/vocum-engine
%{buildroot}%{_bindir}/vocum --help
# Device discovery reaches the installed helper even in a build with no sound server.
reply=$(PIPEWIRE_REMOTE=vocum-rpm-check %{buildroot}%{_bindir}/vocum --list-inputs) || :
echo "$reply" | grep -Eq '"sources":\[|"event":"error"'

%files
%license %{_licensedir}/%{name}/
%doc %{_docdir}/%{name}/
%{_bindir}/vocum
%{_libexecdir}/%{name}/
%{_datadir}/applications/vocum.desktop
%{_datadir}/icons/hicolor/scalable/apps/vocum.svg
