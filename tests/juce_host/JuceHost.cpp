// A VST3 host made with JUCE, as Gig Performer and many other hosts are. It loads SSO-25 the way such a
// host does and prints PASS or FAIL for each step:
//   scan     the plugin is found in its .vst3 bundle, as an instrument
//   play     it plays a chord (sound comes out)
//   window   its window opens inside the host window: no second, separate window, and not blank
//   close    the window closes and the plugin is deleted without a crash
// Each round loads a new copy; round 2 opens the window before the audio starts, as a host restoring a
// project does, and round 3 opens and closes the window twice. A crash ends the program, the last line
// names the step.
//   JuceHost <path to SSO-25.vst3> [results folder] [seconds the window stays open]

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

#if JUCE_WINDOWS
 #include <windows.h>
#elif JUCE_MAC
 #include <CoreGraphics/CoreGraphics.h>
 #include <unistd.h>
#elif JUCE_LINUX
 #include <functional>
 #include <unistd.h>
 namespace x11   // its Window, Font, Time ... are also names of JUCE's
 {
  #include <X11/Xlib.h>
  #include <X11/Xutil.h>
  #include <X11/Xatom.h>
 }
 #undef None
 #undef Bool
 #undef Status
 #undef Success
#endif

using namespace juce;

namespace
{
int failures = 0;

void report (bool ok, const String& step, const String& detail)
{
    if (! ok)
        ++failures;

    std::cout << (ok ? "PASS " : "FAIL ") << step << ": " << detail << std::endl;
}

void say (const String& text)
{
    std::cout << text << std::endl;
}

void pump (int milliseconds)
{
    MessageManager::getInstance()->runDispatchLoopUntil (milliseconds);
}

//==============================================================================
// Visible top-level windows of this process, in screen pixels (top left origin)
struct NativeWindow
{
    juce::Rectangle<int> bounds;
    String name;
};

#if JUCE_LINUX
// this test's own connection, and errors about a window that has just gone are not the end of it
x11::Display* x11Display()
{
    static x11::Display* display = x11::XOpenDisplay (nullptr);
    return display;
}
#endif

Array<NativeWindow> listOwnWindows()
{
    Array<NativeWindow> result;

#if JUCE_WINDOWS
    EnumWindows ([] (HWND hwnd, LPARAM param) -> BOOL
    {
        DWORD pid = 0;
        GetWindowThreadProcessId (hwnd, &pid);

        if (pid == GetCurrentProcessId() && IsWindowVisible (hwnd))
        {
            RECT r;
            GetWindowRect (hwnd, &r);
            wchar_t className[256] = {};
            GetClassNameW (hwnd, className, 255);

            reinterpret_cast<Array<NativeWindow>*> (param)->add ({ { (int) r.left, (int) r.top, (int) (r.right - r.left), (int) (r.bottom - r.top) },
                                                                    String (className) });
        }

        return TRUE;
    }, reinterpret_cast<LPARAM> (&result));

#elif JUCE_MAC
    if (auto list = CGWindowListCopyWindowInfo (kCGWindowListOptionOnScreenOnly | kCGWindowListExcludeDesktopElements, kCGNullWindowID))
    {
        const auto pid = (long) getpid();

        for (CFIndex i = 0; i < CFArrayGetCount (list); ++i)
        {
            auto info = (CFDictionaryRef) CFArrayGetValueAtIndex (list, i);

            long owner = -1, layer = -1;
            CFNumberGetValue ((CFNumberRef) CFDictionaryGetValue (info, kCGWindowOwnerPID), kCFNumberLongType, &owner);
            CFNumberGetValue ((CFNumberRef) CFDictionaryGetValue (info, kCGWindowLayer), kCFNumberLongType, &layer);

            if (owner != pid || layer != 0)
                continue;

            CGRect r;
            CGRectMakeWithDictionaryRepresentation ((CFDictionaryRef) CFDictionaryGetValue (info, kCGWindowBounds), &r);

            long number = 0;
            CFNumberGetValue ((CFNumberRef) CFDictionaryGetValue (info, kCGWindowNumber), kCFNumberLongType, &number);

            result.add ({ { (int) r.origin.x, (int) r.origin.y, (int) r.size.width, (int) r.size.height },
                          "window " + String (number) });
        }

        CFRelease (list);
    }
#elif JUCE_LINUX
    // a window says whose it is with _NET_WM_PID; under a window manager it sits inside the manager's frame
    if (auto* display = x11Display())
    {
        const auto pidAtom = x11::XInternAtom (display, "_NET_WM_PID", 0);
        std::function<void (x11::Window, int)> look = [&] (x11::Window parent, int depth)
        {
            x11::Window root = 0, up = 0, *children = nullptr;
            unsigned int count = 0;
            if (! x11::XQueryTree (display, parent, &root, &up, &children, &count))
                return;

            for (unsigned int i = 0; i < count; ++i)
            {
                x11::XWindowAttributes at = {};
                if (! x11::XGetWindowAttributes (display, children[i], &at) || at.map_state != IsViewable)
                    continue;

                x11::Atom type = 0;
                int format = 0;
                unsigned long items = 0, left = 0;
                unsigned char* data = nullptr;
                long owner = -1;
                if (x11::XGetWindowProperty (display, children[i], pidAtom, 0, 1, 0, ((x11::Atom) 6), &type, &format, &items, &left, &data) == 0 && data != nullptr)
                {
                    if (items > 0) owner = *reinterpret_cast<long*> (data);
                    x11::XFree (data);
                }

                if (owner == (long) getpid())
                {
                    int x = 0, y = 0;
                    x11::Window child = 0;
                    x11::XTranslateCoordinates (display, children[i], root, 0, 0, &x, &y, &child);
                    result.add ({ { x, y, at.width, at.height }, "window " + String::toHexString ((int64) children[i]) });
                }
                else if (depth < 3)
                {
                    look (children[i], depth + 1);
                }
            }

            if (children != nullptr)
                x11::XFree (children);
        };
        look (x11::XDefaultRootWindow (display), 0);
    }
#endif

    return result;
}

// Brightness spread (95th minus 5th percentile, 0-255) of a screen area: a window never drawn is flat (near 0).
// -1 where the screen can't be read here.
int brightnessSpread (juce::Rectangle<int> area, const File& results, const String& name)
{
    std::vector<int> values;

#if JUCE_WINDOWS
    auto screen = GetDC (nullptr);
    auto memory = CreateCompatibleDC (screen);
    auto bitmap = CreateCompatibleBitmap (screen, area.getWidth(), area.getHeight());
    auto old = SelectObject (memory, bitmap);
    BitBlt (memory, 0, 0, area.getWidth(), area.getHeight(), screen, area.getX(), area.getY(), SRCCOPY);
    SelectObject (memory, old);

    BITMAPINFO info = {};
    info.bmiHeader.biSize = sizeof (BITMAPINFOHEADER);
    info.bmiHeader.biWidth = area.getWidth();
    info.bmiHeader.biHeight = -area.getHeight();
    info.bmiHeader.biPlanes = 1;
    info.bmiHeader.biBitCount = 32;
    info.bmiHeader.biCompression = BI_RGB;

    std::vector<uint8> pixels ((size_t) (area.getWidth() * area.getHeight() * 4));
    GetDIBits (memory, bitmap, 0, (UINT) area.getHeight(), pixels.data(), &info, DIB_RGB_COLORS);
    DeleteObject (bitmap);
    DeleteDC (memory);
    ReleaseDC (nullptr, screen);

    Image image (Image::RGB, area.getWidth(), area.getHeight(), true);

    for (int y = 0; y < area.getHeight(); ++y)
        for (int x = 0; x < area.getWidth(); ++x)
        {
            auto* p = &pixels[(size_t) ((y * area.getWidth() + x) * 4)];
            image.setPixelAt (x, y, Colour (p[2], p[1], p[0]));

            if (x % 4 == 0 && y % 4 == 0)
                values.push_back ((p[2] * 3 + p[1] * 6 + p[0]) / 10);
        }

    if (results != File())
        if (auto stream = results.getChildFile (name + ".png").createOutputStream())
            PNGImageFormat().writeImageToStream (image, *stream);

#elif JUCE_MAC
    if (results == File())
        return -1;

    auto png = results.getChildFile (name + ".png");
    ChildProcess capture;
    StringArray args { "screencapture", "-x",
                       "-R" + String (area.getX()) + "," + String (area.getY()) + "," + String (area.getWidth()) + "," + String (area.getHeight()),
                       png.getFullPathName() };

    if (! capture.start (args) || ! capture.waitForProcessToFinish (20000) || ! png.existsAsFile())
        return -1;

    auto image = ImageFileFormat::loadFrom (png);
    if (! image.isValid())
        return -1;

    for (int y = 0; y < image.getHeight(); y += 4)
        for (int x = 0; x < image.getWidth(); x += 4)
        {
            const auto c = image.getPixelAt (x, y);
            values.push_back ((c.getRed() * 3 + c.getGreen() * 6 + c.getBlue()) / 10);
        }
#elif JUCE_LINUX
    auto* display = x11Display();
    if (display == nullptr)
        return -1;

    area = area.getIntersection ({ 0, 0, x11::XDisplayWidth (display, x11::XDefaultScreen (display)), x11::XDisplayHeight (display, x11::XDefaultScreen (display)) });
    auto* picture = area.isEmpty() ? nullptr : x11::XGetImage (display, x11::XDefaultRootWindow (display), area.getX(), area.getY(),
                                                               (unsigned int) area.getWidth(), (unsigned int) area.getHeight(), AllPlanes, ZPixmap);
    if (picture == nullptr)
        return -1;

    Image image (Image::RGB, area.getWidth(), area.getHeight(), true);

    for (int y = 0; y < area.getHeight(); ++y)
        for (int x = 0; x < area.getWidth(); ++x)
        {
            const auto c = XGetPixel (picture, x, y);
            const int red = (int) ((c >> 16) & 255), green = (int) ((c >> 8) & 255), blue = (int) (c & 255);
            image.setPixelAt (x, y, Colour ((uint8) red, (uint8) green, (uint8) blue));

            if (x % 4 == 0 && y % 4 == 0)
                values.push_back ((red * 3 + green * 6 + blue) / 10);
        }

    XDestroyImage (picture);

    if (results != File())
        if (auto stream = results.getChildFile (name + ".png").createOutputStream())
            PNGImageFormat().writeImageToStream (image, *stream);
#else
    ignoreUnused (area, results, name);
    return -1;
#endif

    if (values.empty())
        return -1;

    std::sort (values.begin(), values.end());
    const auto n = values.size();
    return values[n * 95 / 100] - values[n * 5 / 100];
}

// Windows lists windows in physical pixels, macOS in points
float windowsScale (double scale)
{
#if JUCE_WINDOWS
    return (float) scale;
#else
    ignoreUnused (scale);
    return 1.0f;
#endif
}

//==============================================================================
struct HostWindow final : public DocumentWindow
{
    explicit HostWindow (AudioProcessorEditor& editor)
        : DocumentWindow ("JUCE host - SSO-25", Colours::darkgrey, DocumentWindow::allButtons)
    {
        setUsingNativeTitleBar (true);
        setContentNonOwned (&editor, true);
        setTopLeftPosition (80, 80);
        setVisible (true);
    }

    void closeButtonPressed() override {}
};

// Opens the plugin window as a JUCE host does, checks it, closes it
void checkWindow (AudioPluginInstance& plugin, const String& round, const File& results, int seconds)
{
    say ("-- " + round + ": opening the plugin window");
    std::unique_ptr<AudioProcessorEditor> editor (plugin.createEditorAndMakeActive());

    if (editor == nullptr)
    {
        report (false, round + " window", "the plugin made no window");
        return;
    }

    say ("editor size " + String (editor->getWidth()) + " x " + String (editor->getHeight()));

    auto window = std::make_unique<HostWindow> (*editor);
    pump (1000);

    const auto hostArea = window->getScreenBounds();
    const auto content = editor->getScreenBounds();
    const auto scale = Desktop::getInstance().getDisplays().getDisplayForRect (hostArea)->scale;
    say ("host window " + hostArea.toString() + ", plugin area " + content.toString() + ", display scale " + String (scale));

    // The plugin must draw its panel inside the host window: how long it takes the first time
    const auto physical = (content.toFloat() * windowsScale (scale)).toNearestInt();
    const auto shot = round.replaceCharacter (' ', '-');
    const auto start = Time::getMillisecondCounter();
    int spread = brightnessSpread (physical, results, shot);

    while (spread >= 0 && spread <= 20 && Time::getMillisecondCounter() - start < (uint32) seconds * 1000)
    {
        pump (500);
        spread = brightnessSpread (physical, results, shot);
    }

    if (spread >= 0)
        report (spread > 20, round + " panel drawn",
                "brightness spread " + String (spread) + (spread > 20 ? ", " + String ((int) (Time::getMillisecondCounter() - start) + 1000) + " ms after opening"
                                                                       : " (still blank after " + String (seconds + 1) + " s)"));

    const auto windows = listOwnWindows();
    Array<NativeWindow> outside;

    for (const auto& w : windows)
    {
        say ("  top-level window " + w.name + " " + w.bounds.toString());

        // The host window itself (its frame may be larger than the JUCE area) or a window glued inside it
        const auto logical = (w.bounds.toFloat() / windowsScale (scale)).toNearestInt();
        if (! logical.expanded (2).contains (hostArea) && ! hostArea.expanded (2).contains (logical))
            outside.add (w);
    }

#if JUCE_WINDOWS || JUCE_MAC || JUCE_LINUX
    report (outside.isEmpty(), round + " window",
            outside.isEmpty() ? String (windows.size()) + " top-level window(s), all inside the host window"
                              : String (outside.size()) + " window(s) outside the host window: the plugin opened a separate window");
#endif

    say ("-- " + round + ": closing the plugin window");
    window->clearContentComponent();
    window.reset();
    editor.reset();
    pump (300);
}

float playChord (AudioPluginInstance& plugin, int blocks)
{
    const int blockSize = 512;
    AudioBuffer<float> buffer (jmax (2, plugin.getTotalNumOutputChannels()), blockSize);
    float peak = 0.0f;

    for (int block = 0; block < blocks; ++block)
    {
        MidiBuffer midi;

        if (block == 0)
            for (auto note : { 60, 64, 67 })
                midi.addEvent (MidiMessage::noteOn (1, note, (uint8) 100), 0);

        if (block == blocks - 1)
            for (auto note : { 60, 64, 67 })
                midi.addEvent (MidiMessage::noteOff (1, note), 0);

        buffer.clear();
        plugin.processBlock (buffer, midi);
        peak = jmax (peak, buffer.getMagnitude (0, blockSize));
    }

    return peak;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc < 2)
    {
        std::cout << "usage: JuceHost <SSO-25.vst3> [results folder] [seconds]" << std::endl;
        return 2;
    }

    ScopedJuceInitialiser_GUI gui;

    const File bundle (File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    const File results = argc > 2 ? File::getCurrentWorkingDirectory().getChildFile (argv[2]) : File();
    const int seconds = argc > 3 ? jmax (1, atoi (argv[3])) : 3;

    if (results != File())
        results.createDirectory();

    AudioPluginFormatManager formats;
    addDefaultFormatsToManager (formats);

    VST3PluginFormat* vst3 = nullptr;
    for (auto* format : formats.getFormats())
        if (auto* f = dynamic_cast<VST3PluginFormat*> (format))
            vst3 = f;

    if (vst3 == nullptr)
    {
        report (false, "scan", "this JUCE build has no VST3 hosting");
        return 1;
    }

    // 1. scan, as a JUCE host's plugin scanner does
    say ("-- scanning " + bundle.getFullPathName());
    OwnedArray<PluginDescription> found;
    vst3->findAllTypesForFile (found, bundle.getFullPathName());

    for (auto* d : found)
        say ("found: " + d->name + " by " + d->manufacturerName + ", " + d->category + ", version " + d->version
             + ", instrument " + String (d->isInstrument ? "yes" : "no") + ", inputs " + String (d->numInputChannels)
             + ", outputs " + String (d->numOutputChannels) + ", id " + d->createIdentifierString());

    report (found.size() == 1 && found[0]->isInstrument, "scan",
            String (found.size()) + " plugin(s) found" + (found.size() == 1 && ! found[0]->isInstrument ? " (not an instrument)" : ""));

    if (found.isEmpty())
        return 1;

    for (int round = 1; round <= 3; ++round)
    {
        const auto name = "round " + String (round);
        say ("-- " + name + ": loading");

        String error;
        auto plugin = formats.createPluginInstance (*found[0], 48000.0, 512, error);

        if (plugin == nullptr)
        {
            report (false, name + " load", error);
            continue;
        }

        say ("loaded " + plugin->getName() + ", buses in/out " + String (plugin->getBusCount (true)) + "/" + String (plugin->getBusCount (false))
             + ", parameters " + String (plugin->getParameters().size()));

        if (round == 2)
            checkWindow (*plugin, name + " before audio", results, seconds);

        plugin->setPlayConfigDetails (0, plugin->getTotalNumOutputChannels(), 48000.0, 512);
        plugin->prepareToPlay (48000.0, 512);

        const auto peak = playChord (*plugin, 40);
        report (peak > 0.001f, name + " play", "peak " + String (peak, 4));

        checkWindow (*plugin, name, results, seconds);

        if (round == 3)
            checkWindow (*plugin, name + " reopened", results, seconds);

        say ("-- " + name + ": deleting the plugin");
        plugin->releaseResources();
        plugin.reset();
        pump (200);
        report (true, name + " close", "plugin deleted");
    }

    say (failures == 0 ? "all passed" : String (failures) + " failure(s)");
    return failures == 0 ? 0 : 1;
}
