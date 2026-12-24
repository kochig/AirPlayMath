# AirPlayMath macOS components

The application is distributed under GPL v3. Source code, build scripts and exact dependency URLs are in the [AirPlayMath repository](https://github.com/kochig/AirPlayMath), including the modified AirPlay-Windows and libuxplay sources.

* Qt Base 6.8.3, dynamic frameworks and platform plugins. [Sources and license texts](https://download.qt.io/archive/qt/6.8/6.8.3/submodules/).
* GStreamer 1.28.6 runtime and plugins from the official macOS distribution. [Sources](https://gstreamer.freedesktop.org/src/) and [build recipes](https://gitlab.freedesktop.org/gstreamer/cerbero/-/tree/1.28.6).
* [libplist 2.9.0](https://github.com/libimobiledevice/libplist/releases/tag/2.9.0).
* [OpenSSL 3](https://openssl-library.org/source/) from the macOS build environment.

Components are dynamically linked. The bundle contains relocated binaries for a single architecture. See the accompanying license notices for the respective terms.
