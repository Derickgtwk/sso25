// The ASIO driver of the Windows Standalone app (built only into the Standalone, only on Windows).
//
// It is YUP's ASIO device (JUCE's), built here on its own instead of inside YUP's device code, so
// that only the Standalone app has it: the VST3 and CLAP plugins never open an audio device and
// keep nothing of the ASIO SDK.
//
// The ASIO SDK is Steinberg's, used under its GPLv3 license (owner's choice, 2026-12-13): the
// Windows Standalone app that is built with it is distributed under the GNU GPL version 3 (the
// text goes in the Windows zip, packaging/licenses/GPL-3.0.txt). The source code of SSO-25 itself
// stays in the public domain (LICENSE). "ASIO" is a trademark of Steinberg Media Technologies GmbH.
// CMakeLists.txt downloads the SDK (download.steinberg.net) and checks it against its SHA-256.

#define YUP_CORE_INCLUDE_COM_SMART_PTR 1
#define YUP_CORE_INCLUDE_NATIVE_HEADERS 1
#define YUP_EVENTS_INCLUDE_WIN32_MESSAGE_WINDOW 1
#undef YUP_ASIO
#define YUP_ASIO 1

#include <yup_audio_devices/yup_audio_devices.h>
#include <yup_audio_devices/audio_io/yup_SampleRateHelpers.cpp>

#include <iasiodrv.h>
#include <yup_audio_devices/native/yup_ASIO_windows.cpp>

namespace yup
{
AudioIODeviceType* sso25CreateAsioDeviceType()
{
    return new ASIOAudioIODeviceType();
}
} // namespace yup
