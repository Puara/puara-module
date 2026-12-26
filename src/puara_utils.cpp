#include "puara_utils.hpp"
#include "puara_config.hpp"
#include "puara_logger.hpp"

#include <cstdio>
#include <iostream>

namespace PuaraAPI
{
void find_and_replace(std::string old_text, std::string new_text, std::string& str)
{
  std::size_t old_text_position = str.find(old_text);
  while(old_text_position != std::string::npos)
  {
    str.replace(old_text_position, old_text.length(), new_text);
    old_text_position = str.find(old_text, old_text_position + new_text.length());
  }
  ESP_LOGV(PUARA_WEB_TAG,"http (find_and_replace): Success");
}

void find_and_replace(std::string old_text, double new_number, std::string& str)
{
  std::string conversion = std::to_string(new_number);
  std::size_t old_text_position = str.find(old_text);
  while(old_text_position != std::string::npos)
  {
    str.replace(old_text_position, old_text.length(), conversion);
    old_text_position = str.find(old_text, old_text_position + conversion.length());
  }
  ESP_LOGV(PUARA_WEB_TAG,"http (find_and_replace): Success");
}

void find_and_replace(std::string old_text, unsigned int new_number, std::string& str)
{
  std::string conversion = std::to_string(new_number);
  std::size_t old_text_position = str.find(old_text);
  while(old_text_position != std::string::npos)
  {
    str.replace(old_text_position, old_text.length(), conversion);
    old_text_position = str.find(old_text, old_text_position + conversion.length());
  }
  ESP_LOGV(PUARA_WEB_TAG,"http (find_and_replace): Success");
}

void checkmark(std::string old_text, bool value, std::string& str)
{
  std::size_t old_text_position = str.find(old_text);
  if(old_text_position != std::string::npos)
  {
    std::string conversion;
    if(value)
    {
      conversion = "checked";
    }
    else
    {
      conversion = "";
    }
    str.replace(old_text_position, old_text.length(), conversion);
    ESP_LOGI(PUARA_WEB_TAG,"http (checkmark): Success");
  }
  else
  {
    ESP_LOGW(PUARA_WEB_TAG,"http (checkmark): Could not find the requested string");
  }
}

std::vector<std::pair<std::string, std::string>> parseFormBody(std::string_view body)
{
  std::vector<std::pair<std::string, std::string>> fields;
  std::size_t start = 0;
  while(start <= body.size())
  {
    std::size_t end = body.find('&', start);
    if(end == std::string_view::npos)
    {
      end = body.size();
    }
    const std::string_view field = body.substr(start, end - start);
    if(!field.empty())
    {
      const std::size_t equals = field.find('=');
      if(equals == std::string_view::npos)
      {
        fields.emplace_back(std::string{field}, std::string{});
      }
      else
      {
        fields.emplace_back(
            std::string{field.substr(0, equals)}, std::string{field.substr(equals + 1)});
      }
    }
    start = end + 1;
  }
  return fields;
}

std::string urlDecode(std::string text)
{
  std::string escaped;
  for(auto i = text.begin(), nd = text.end(); i < nd; ++i)
  {
    auto c = (*i);
    switch(c)
    {
      case '%':
        if(i + 2 < nd)
        {
          const char hs[]{i[1], i[2], '\0'};
          escaped += static_cast<char>(strtol(hs, nullptr, 16));
          i += 2;
        }
        else
        {
          escaped += c;
        }
        break;
      case '+':
        escaped += ' ';
        break;
      default:
        escaped += c;
    }
  }
  return escaped;
}

std::string htmlEscape(std::string_view text)
{
  std::string escaped;
  escaped.reserve(text.size());
  for(const char c : text)
  {
    switch(c)
    {
      case '&':
        escaped += "&amp;";
        break;
      case '<':
        escaped += "&lt;";
        break;
      case '>':
        escaped += "&gt;";
        break;
      case '"':
        escaped += "&quot;";
        break;
      case '\'':
        escaped += "&#39;";
        break;
      // An escaped value cannot form a %PLACEHOLDER% for a later find_and_replace.
      case '%':
        escaped += "&#37;";
        break;
      default:
        escaped += c;
    }
  }
  return escaped;
}

std::string format_mac(const unsigned char (&address)[6])
{
  char text[18];
  std::snprintf(
      text, sizeof(text), "%02x:%02x:%02x:%02x:%02x:%02x", address[0], address[1], address[2],
      address[3], address[4], address[5]);
  return text;
}
}
