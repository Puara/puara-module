#pragma once
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace PuaraAPI
{
// The integer, float and boolean types of OSC all become a double
using OSCArgument = std::variant<double, std::string>;

struct OSCMessage
{
  std::string address;
  std::vector<OSCArgument> arguments;
};

// SLIP framing, which OSC 1.1 uses on serial ports. The end byte is never part of UTF-8
// text, so frames and text can share a port.
inline constexpr char slip_end = '\xC0';
inline constexpr char slip_escape = '\xDB';
inline constexpr char slip_escaped_end = '\xDC';
inline constexpr char slip_escaped_escape = '\xDD';
std::string slip_encode(std::string_view packet);

// Binary form. A packet is a message or a bundle, whose time tag is ignored.
std::string encode_osc(const OSCMessage& message);
std::optional<std::vector<OSCMessage>> decode_osc(std::string_view packet);

// Text form, for people who type in a serial monitor: /Puara_001/config/wifiSSID "studio"
// Quotes are optional around text without spaces that does not look like a number.
std::string format_osc_text(const OSCMessage& message);
std::optional<OSCMessage> parse_osc_text(std::string_view line);

// Compares a name with a pattern that can hold the OSC wildcards * and ?
bool matches_osc_pattern(std::string_view pattern, std::string_view name);
}
