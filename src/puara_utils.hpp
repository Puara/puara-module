#pragma once
#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include <string>
#include <string_view>

#include <utility>
#include <vector>

namespace PuaraAPI
{

void find_and_replace(std::string old_text, std::string new_text, std::string& str);
void find_and_replace(std::string old_text, double new_number, std::string& str);
void find_and_replace(std::string old_text, unsigned int new_number, std::string& str);
void checkmark(std::string old_text, bool value, std::string& str);
std::string urlDecode(std::string text);
std::string htmlEscape(std::string_view text);
// Text of a hardware address, for example "24:0a:c4:00:00:01"
std::string format_mac(const unsigned char (&address)[6]);

template <auto Method, typename T>
void createTask(T* object, std::string_view name, uint32_t stack_depth)
{
  xTaskCreate(+[](void* p) {
    (static_cast<T*>(p)->*Method)();
    // A FreeRTOS task must not return, so the task deletes itself when the method ends.
    vTaskDelete(NULL);
  }, name.data(), stack_depth, object, 10, NULL);
}

// Splits an application/x-www-form-urlencoded body into (name, value) pairs. The names
// and values stay encoded. A field without "=" gets an empty value.
std::vector<std::pair<std::string, std::string>> parseFormBody(std::string_view body);
}
