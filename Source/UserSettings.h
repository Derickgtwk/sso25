#pragma once
#include "../cmake/sso25_xml_file.h"
#include <atomic>

// Settings of the user, not of a project or a preset (owner, 2026-12-08: "a configuration of the
// user that stays until he changes it"): the same in every instance and every project on this
// computer: the amp oversampling and the console's arrangement.
//
// They live in one small XML file in the system's usual place for an application's settings:
//   Windows  %APPDATA%\SSO-25\settings.xml
//   macOS    ~/Library/Application Support/SSO-25/settings.xml
//   Linux    $XDG_CONFIG_HOME/SSO-25/settings.xml (~/.config/SSO-25/settings.xml)
// Presets are never written by the plugin on its own (the user always picks where); this file is
// not a preset and is written only when the user changes a setting.
//
// The values are kept once per process (every instance in it sees the same numbers at once); an
// instance in another process (a bridged or sandboxed host) picks a change up from the file when
// it next polls it (poll(), from a timer of the message thread).
namespace lowrey
{
class UserSettings
{
public:
    static constexpr int kDefaultAmpOversampling = 1;   // Off (owner, 2026-12-08)

    static yup::File getFile()
    {
       #if YUP_MAC
        auto dir = yup::File ("~/Library/Application Support");   // YUP's application data folder there is ~/Library itself
       #else
        auto dir = yup::File::getSpecialLocation (yup::File::userApplicationDataDirectory);   // AppData\Roaming, $XDG_CONFIG_HOME
       #endif
        return dir.getChildFile ("SSO-25").getChildFile ("settings.xml");
    }

    // 1 (off), 2, 4, 8 or 16 at 44.1/48 kHz. Message thread (the first call reads the file).
    static int getAmpOversampling() { load(); return state().oversampling.load(); }
    // The same on the audio thread, which never touches the file (the processor's constructor has
    // read it already).
    static int ampOversamplingNow() noexcept { return state().oversampling.load(); }

    // The user chose it (message thread): every instance takes it and the file keeps it.
    static void setAmpOversampling (int f)
    {
        load();
        state().oversampling = validOversampling (f);
        state().oversamplingChosen = true;
        save();
    }

    // A project saved before this setting moved out of it carries its own oversampling: the first
    // such project with one chosen (not Off, the default) on a computer that has no settings yet
    // hands it over, once (message thread).
    static void adoptFromOldProject (int f)
    {
        load();
        f = validOversampling (f);
        if (f == kDefaultAmpOversampling || state().oversamplingChosen) return;
        state().oversampling = f;
        state().oversamplingChosen = true;
        save();
    }

    // Message thread, now and then: reads the file again if another process changed it.
    static void poll()
    {
        load();
        auto& s = state();
        const auto t = getFile().getLastModificationTime();
        if (t != s.fileTime) read (t);
    }

    // Where the controls stand on the panel: 0 the Lincolnwood's places, 1 for playing, 2 with drawbars (message thread). A window
    // that is open keeps its own until it is opened again.
    static int getPanel() { poll(); return state().panel; }
    static void setPanel (int p)
    {
        poll();
        state().panel = validPanel (p);
        save();
    }

    static int validPanel (int p) noexcept { return p == 1 || p == 2 ? p : 0; }

    static int validOversampling (int f) noexcept
    {
        int v = 1;
        while (v < f && v < 16) v *= 2;   // 1, 2, 4, 8, 16
        return v;
    }

private:
    struct State
    {
        std::atomic<int> oversampling { kDefaultAmpOversampling };
        bool oversamplingChosen = false;   // in the file: an old project's no longer counts
        int panel = 0;
        yup::Time fileTime;
        bool loaded = false;
    };
    static State& state() noexcept { static State s; return s; }

    static void load()
    {
        auto& s = state();
        if (s.loaded) return;
        s.loaded = true;
        read (getFile().getLastModificationTime());
    }

    static void read (yup::Time t)
    {
        auto& s = state();
        s.fileTime = t;
        if (auto xml = readXmlFile (getFile(), "SSO25Settings"))
        {
            s.oversamplingChosen = xml->hasAttribute ("ampOversampling");
            s.oversampling = validOversampling (xml->getIntAttribute ("ampOversampling", kDefaultAmpOversampling));
            s.panel = validPanel (xml->getIntAttribute ("panel", 0));
        }
    }

    static void save()
    {
        auto& s = state();
        const auto file = getFile();
        yup::XmlElement xml ("SSO25Settings");
        if (s.oversamplingChosen) xml.setAttribute ("ampOversampling", s.oversampling.load());
        if (s.panel != 0) xml.setAttribute ("panel", s.panel);
        writeXmlFile (file, xml);
        s.fileTime = file.getLastModificationTime();
    }
};
} // namespace lowrey
