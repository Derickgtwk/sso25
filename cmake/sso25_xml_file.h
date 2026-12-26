// The small XML files SSO-25 keeps on this computer: settings.xml (Source/UserSettings.h) and the
// Standalone's midi-inputs.xml and outputs.xml, included there by the patches of YUP's wrapper. All are
// read and written here, one way.
#pragma once
#include <yup_core/yup_core.h>
#if YUP_EMSCRIPTEN
 #include <emscripten.h>
#endif

namespace lowrey
{
// The file's root element; nullptr if there is no file (or no place for one), or it is damaged or another's
inline std::unique_ptr<yup::XmlElement> readXmlFile (const yup::File& file, const char* rootName)
{
    auto root = file.existsAsFile() ? yup::parseXML (file) : nullptr;
    return root != nullptr && root->hasTagName (rootName) ? std::move (root) : nullptr;
}

// False if it could not be written. The old file stays whole until the new one is complete.
inline bool writeXmlFile (const yup::File& file, const yup::XmlElement& root)
{
    return file != yup::File() && file.getParentDirectory().createDirectory() && file.replaceWithText (root.toString());
}

#if YUP_EMSCRIPTEN
// The browser version has no files that last: its localStorage holds the text, under "sso25." and the root's name.
inline std::unique_ptr<yup::XmlElement> readXmlFromBrowser (const char* rootName)
{
    std::vector<char> text (32768, 0);
    EM_ASM ({
        try { stringToUTF8 (localStorage.getItem ("sso25." + UTF8ToString ($0)) || "", $1, $2); } catch (e) {}
    }, rootName, text.data(), (int) text.size());
    auto root = text[0] != 0 ? yup::parseXML (yup::String::fromUTF8 (text.data())) : nullptr;
    return root != nullptr && root->hasTagName (rootName) ? std::move (root) : nullptr;
}

inline void writeXmlToBrowser (const yup::XmlElement& root)
{
    const auto name = root.getTagName(), text = root.toString();
    EM_ASM ({
        try { localStorage.setItem ("sso25." + UTF8ToString ($0), UTF8ToString ($1)); } catch (e) {}
    }, name.toRawUTF8(), text.toRawUTF8());
}
#endif
} // namespace lowrey
