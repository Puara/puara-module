#include "puara_osc.hpp"

#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <utility>

namespace PuaraAPI
{
namespace
{
constexpr std::string_view bundle_header{"#bundle\0", 8};
constexpr std::size_t bundle_time_tag_size = 8;
constexpr int max_bundle_depth = 4;

bool fits_int32(double value)
{
  return value >= std::numeric_limits<int32_t>::min()
         && value <= std::numeric_limits<int32_t>::max() && std::trunc(value) == value;
}

void append_big_endian(std::string& out, uint32_t value)
{
  for(int shift = 24; shift >= 0; shift -= 8)
  {
    out.push_back(static_cast<char>((value >> shift) & 0xFF));
  }
}

void append_padded_string(std::string& out, std::string_view text)
{
  // a null character would end the string early
  text = text.substr(0, text.find('\0'));
  out.append(text);
  out.append(4 - text.size() % 4, '\0');
}

// The float 0.1 is 0.10000000149 as a double. This returns 0.1, the shortest decimal value
// that gives the same float, so a setting shows the value that the host sent.
double shortest_double(float value)
{
  char text[32];
  for(int digits = 6; digits <= 9; digits++)
  {
    snprintf(text, sizeof(text), "%.*g", digits, static_cast<double>(value));
    if(std::strtof(text, nullptr) == value)
    {
      return std::strtod(text, nullptr);
    }
  }
  return value;
}

// Reads the fields of a packet, and refuses to read past its end
struct Reader
{
  std::string_view data;
  std::size_t position = 0;

  bool at_end() const { return position == data.size(); }

  bool read_big_endian(int bytes, uint64_t& value)
  {
    if(data.size() - position < static_cast<std::size_t>(bytes))
    {
      return false;
    }
    value = 0;
    for(int i = 0; i < bytes; i++)
    {
      value = (value << 8) | static_cast<unsigned char>(data[position++]);
    }
    return true;
  }

  bool read_string(std::string_view& text)
  {
    const std::size_t end = data.find('\0', position);
    if(end == std::string_view::npos)
    {
      return false;
    }
    const std::size_t next = position + ((end - position) / 4 + 1) * 4;
    if(next > data.size())
    {
      return false;
    }
    text = data.substr(position, end - position);
    position = next;
    return true;
  }
};

template <typename To, typename From>
To copy_bits(From value)
{
  static_assert(sizeof(To) == sizeof(From));
  To result;
  std::memcpy(&result, &value, sizeof(result));
  return result;
}

bool decode_argument(Reader& reader, char type, OSCMessage& message)
{
  uint64_t bits = 0;
  switch(type)
  {
    case 'i':
      if(!reader.read_big_endian(4, bits))
        return false;
      message.arguments.push_back(static_cast<double>(static_cast<int32_t>(bits)));
      return true;
    case 'h':
      if(!reader.read_big_endian(8, bits))
        return false;
      message.arguments.push_back(static_cast<double>(static_cast<int64_t>(bits)));
      return true;
    case 'f':
      if(!reader.read_big_endian(4, bits))
        return false;
      message.arguments.push_back(shortest_double(copy_bits<float>(static_cast<uint32_t>(bits))));
      return true;
    case 'd':
      if(!reader.read_big_endian(8, bits))
        return false;
      message.arguments.push_back(copy_bits<double>(bits));
      return true;
    case 'T':
    case 'F':
      message.arguments.push_back(type == 'T' ? 1.0 : 0.0);
      return true;
    case 's':
    case 'S': {
      std::string_view text;
      if(!reader.read_string(text))
        return false;
      message.arguments.push_back(std::string{text});
      return true;
    }
    default:
      return false;
  }
}

bool decode_message(std::string_view packet, std::vector<OSCMessage>& messages)
{
  Reader reader{packet};
  std::string_view address;
  if(!reader.read_string(address) || address.empty() || address.front() != '/')
  {
    return false;
  }
  OSCMessage message{std::string{address}, {}};
  // some senders leave out the type tags of a message without arguments
  if(!reader.at_end())
  {
    std::string_view types;
    if(!reader.read_string(types) || types.empty() || types.front() != ',')
    {
      return false;
    }
    for(const char type : types.substr(1))
    {
      if(!decode_argument(reader, type, message))
      {
        return false;
      }
    }
  }
  messages.push_back(std::move(message));
  return true;
}

bool decode_packet(std::string_view packet, std::vector<OSCMessage>& messages, int depth)
{
  if(packet.substr(0, bundle_header.size()) != bundle_header)
  {
    return decode_message(packet, messages);
  }
  if(depth >= max_bundle_depth || packet.size() < bundle_header.size() + bundle_time_tag_size)
  {
    return false;
  }
  Reader reader{packet, bundle_header.size() + bundle_time_tag_size};
  while(!reader.at_end())
  {
    uint64_t size = 0;
    if(!reader.read_big_endian(4, size) || size > packet.size() - reader.position
       || !decode_packet(packet.substr(reader.position, size), messages, depth + 1))
    {
      return false;
    }
    reader.position += size;
  }
  return true;
}

// The text form of an address or of a text argument
std::string quote(std::string_view text)
{
  std::string quoted = "\"";
  for(const char c : text)
  {
    switch(c)
    {
      case '"':
      case '\\':
        quoted.push_back('\\');
        quoted.push_back(c);
        break;
      case '\n':
        quoted.append("\\n");
        break;
      case '\r':
        quoted.append("\\r");
        break;
      default:
        quoted.push_back(c);
    }
  }
  quoted.push_back('"');
  return quoted;
}

struct Token
{
  std::string text;
  bool quoted = false;
};

// Reads the token at the start of line and removes it from line. Returns false when a
// quote is missing.
bool read_token(std::string_view& line, Token& token)
{
  token = {};
  if(line.front() != '"')
  {
    const std::size_t end = line.find_first_of(" \t");
    token.text = line.substr(0, end);
    line.remove_prefix(token.text.size());
    return true;
  }
  token.quoted = true;
  for(std::size_t i = 1; i < line.size(); i++)
  {
    char c = line[i];
    if(c == '"')
    {
      line.remove_prefix(i + 1);
      return line.empty() || line.front() == ' ' || line.front() == '\t';
    }
    if(c == '\\' && i + 1 < line.size())
    {
      c = line[++i];
      if(c == 'n')
        c = '\n';
      else if(c == 'r')
        c = '\r';
    }
    token.text.push_back(c);
  }
  return false;
}

std::optional<double> parse_number(const std::string& text)
{
  // strtod also accepts words such as "nan" and "infinity"
  if(text.find_first_not_of("0123456789+-.eE") != std::string::npos)
  {
    return std::nullopt;
  }
  char* end = nullptr;
  const double value = std::strtod(text.c_str(), &end);
  if(end == text.c_str() || *end != '\0' || !std::isfinite(value))
  {
    return std::nullopt;
  }
  return value;
}
}

std::string slip_encode(std::string_view packet)
{
  // an end byte on each side separates the frame from the text around it
  std::string frame(1, slip_end);
  for(const char c : packet)
  {
    if(c == slip_end)
    {
      frame.push_back(slip_escape);
      frame.push_back(slip_escaped_end);
    }
    else if(c == slip_escape)
    {
      frame.push_back(slip_escape);
      frame.push_back(slip_escaped_escape);
    }
    else
    {
      frame.push_back(c);
    }
  }
  frame.push_back(slip_end);
  return frame;
}

std::string encode_osc(const OSCMessage& message)
{
  std::string types = ",";
  std::string values;
  for(const auto& argument : message.arguments)
  {
    if(const auto* text = std::get_if<std::string>(&argument))
    {
      types.push_back('s');
      append_padded_string(values, *text);
      continue;
    }
    const double number = std::get<double>(argument);
    if(fits_int32(number))
    {
      types.push_back('i');
      append_big_endian(values, static_cast<uint32_t>(static_cast<int32_t>(number)));
    }
    else
    {
      types.push_back('f');
      append_big_endian(values, copy_bits<uint32_t>(static_cast<float>(number)));
    }
  }
  std::string packet;
  append_padded_string(packet, message.address);
  append_padded_string(packet, types);
  packet.append(values);
  return packet;
}

std::optional<std::vector<OSCMessage>> decode_osc(std::string_view packet)
{
  std::vector<OSCMessage> messages;
  if(!decode_packet(packet, messages, 0))
  {
    return std::nullopt;
  }
  return messages;
}

std::string format_osc_text(const OSCMessage& message)
{
  std::string line = message.address.find_first_of(" \t\r\n\"") == std::string::npos
                         ? message.address
                         : quote(message.address);
  for(const auto& argument : message.arguments)
  {
    line.push_back(' ');
    if(const auto* text = std::get_if<std::string>(&argument))
    {
      line.append(quote(*text));
    }
    else
    {
      char number[32];
      snprintf(number, sizeof(number), "%.10g", std::get<double>(argument));
      line.append(number);
    }
  }
  return line;
}

std::optional<OSCMessage> parse_osc_text(std::string_view line)
{
  OSCMessage message;
  bool has_address = false;
  while(true)
  {
    const std::size_t start = line.find_first_not_of(" \t");
    if(start == std::string_view::npos)
    {
      break;
    }
    line.remove_prefix(start);
    Token token;
    if(!read_token(line, token))
    {
      return std::nullopt;
    }
    if(!has_address)
    {
      message.address = std::move(token.text);
      has_address = true;
      continue;
    }
    if(const auto number = token.quoted ? std::nullopt : parse_number(token.text))
    {
      message.arguments.push_back(*number);
    }
    else
    {
      message.arguments.push_back(std::move(token.text));
    }
  }
  if(message.address.empty() || message.address.front() != '/')
  {
    return std::nullopt;
  }
  return message;
}

bool matches_osc_pattern(std::string_view pattern, std::string_view name)
{
  std::size_t p = 0;
  std::size_t n = 0;
  // position after the last *, and the first character of the name that follows its match
  std::size_t after_star = std::string_view::npos;
  std::size_t star_end = 0;
  while(n < name.size())
  {
    if(p < pattern.size() && pattern[p] == '*')
    {
      after_star = ++p;
      star_end = n;
    }
    else if(p < pattern.size() && (pattern[p] == '?' || pattern[p] == name[n]))
    {
      p++;
      n++;
    }
    else if(after_star != std::string_view::npos)
    {
      p = after_star;
      n = ++star_end;
    }
    else
    {
      return false;
    }
  }
  return pattern.find_first_not_of('*', p) == std::string_view::npos;
}
}
