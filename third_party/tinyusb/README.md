# TinyUSB MIDI host provenance

The USB adapter uses the already-installed normal Arduino ESP32 core3.3.12 SDK
(IDF5.5.5), TinyUSB0.21.0. Actual SDK header/archive/configuration hashes are in
SDK_PROVENANCE.json and checked before the build. This is independent of the
installed Launcher bootloader; no bootloader/partition image is installed.

TinyUSB is MIT, Ha Thach; its full notice is retained in LICENSE. No TinyUSB
class/parser source or GPL FM1/Outrigger code was copied. Existing linked SDK
components and Arduino core have separate obligations. Public binary release
still requires complete source/relink/controller/notice review.
