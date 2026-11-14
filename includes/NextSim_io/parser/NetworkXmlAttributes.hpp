//! NextSim IO
//! \file : NetworkXmlAttributes.hpp
//! \brief Reading required network.xml attributes. A missing attribute used to be reported without saying
//! where ("Element should have 'type' attribute") or dereferenced as a null pointer, and text that is not
//! a number was read as 0; these name the node or link and the element instead.

#ifndef NEXTSIM_IO_NETWORK_XML_ATTRIBUTES_HPP
#define NEXTSIM_IO_NETWORK_XML_ATTRIBUTES_HPP

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <stdexcept>
#include <string>

#include <NextSim_io/tinyapi/tinyxml.h>

namespace NextSimIO
{
/**
 * @param owner The node or link the element is on ("node 123", "link 20001 lane 0"); empty when the
 *        owner's own id is the missing attribute
 */
inline std::runtime_error MissingAttribute(const std::string& owner, const TiXmlElement* element,
                                           const char* attribute)
{
    return std::runtime_error("network.xml: " + (owner.empty() ? std::string() : owner + ": ") + "<" +
                              element->Value() + "> has no '" + attribute + "' attribute");
}

inline const char* RequiredAttribute(const std::string& owner, const TiXmlElement* element, const char* attribute)
{
    const char* value = element->Attribute(attribute);
    if (value == nullptr)
        throw MissingAttribute(owner, element, attribute);
    return value;
}

namespace Detail
{
inline bool OnlySpaceLeft(const char* end)
{
    while (*end != '\0' && std::isspace(static_cast<unsigned char>(*end)))
        ++end;
    return *end == '\0';
}

inline std::runtime_error NotA(const char* what, const std::string& owner, const TiXmlElement* element,
                               const char* attribute, const char* text)
{
    return std::runtime_error("network.xml: " + (owner.empty() ? std::string() : owner + ": ") + "<" +
                              element->Value() + "> '" + attribute + "' is not " + what + ": \"" + text + "\"");
}
}  // namespace Detail

//! A required attribute that holds a whole number (an id, a lane index, a count)
inline long long WholeNumber(const std::string& owner, const TiXmlElement* element, const char* attribute)
{
    const char* text = RequiredAttribute(owner, element, attribute);
    char* end = nullptr;
    errno = 0;
    const long long value = std::strtoll(text, &end, 10);
    if (end == text || !Detail::OnlySpaceLeft(end) || errno == ERANGE)
        throw Detail::NotA("a whole number", owner, element, attribute, text);
    return value;
}

//! A required attribute that holds a number
inline double Number(const std::string& owner, const TiXmlElement* element, const char* attribute)
{
    const char* text = RequiredAttribute(owner, element, attribute);
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text, &end);
    if (end == text || !Detail::OnlySpaceLeft(end) || errno == ERANGE)
        throw Detail::NotA("a number", owner, element, attribute, text);
    return value;
}

//! An optional number attribute: missing or empty gives the default
inline double NumberOr(const std::string& owner, const TiXmlElement* element, const char* attribute,
                       double fallback)
{
    const char* text = element->Attribute(attribute);
    if (text == nullptr || !*text)
        return fallback;
    return Number(owner, element, attribute);
}
}  // namespace NextSimIO

#endif
