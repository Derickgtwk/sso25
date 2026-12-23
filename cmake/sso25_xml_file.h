// The small XML files SSO-25 keeps on this computer: settings.xml (Source/UserSettings.h) and the
// Standalone's midi-inputs.xml and outputs.xml, included there by the patches of YUP's wrapper. All are
// read and written here, one way.
#pragma once
#include <yup_core/yup_core.h>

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
} // namespace lowrey
