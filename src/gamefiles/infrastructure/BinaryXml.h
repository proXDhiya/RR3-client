// Android's compiled XML (the AndroidManifest.xml of an APK): reads one attribute of one element.
#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace rr3::gamefiles {

// The text of the first <element attribute="..."> in the document, or nothing when the document is
// not compiled XML, has no such attribute, or the attribute is not text.
std::optional<std::string> binaryXmlAttribute(const std::vector<std::uint8_t>& document,
                                              const std::string& element,
                                              const std::string& attribute);

}  // namespace rr3::gamefiles
