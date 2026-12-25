#pragma once
#include <string_view>
namespace PuaraAPI
{
struct MDNSService
{
  // Returns false when mDNS could not start
  bool start(std::string_view device_name, std::string_view instance_name);
};
} 