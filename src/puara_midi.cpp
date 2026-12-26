#include "puara_midi.hpp"

#include <algorithm>

namespace PuaraAPI
{
// A program change and a channel pressure have one data byte, the other messages have two
static bool has_one_data_byte(uint8_t status)
{
  const uint8_t type = status & 0xF0;
  return type == MIDI_PROGRAM_CHANGE || type == MIDI_CHANNEL_PRESSURE;
}

std::vector<uint8_t> encode_ble_midi(MidiType type, int channel, int data1, int data2, uint32_t timestamp)
{
  const uint8_t status = type | (std::clamp(channel, 1, 16) - 1);
  // The packet starts with a timestamp of 13 bits, in two bytes
  std::vector<uint8_t> packet{
      static_cast<uint8_t>(0x80 | ((timestamp >> 7) & 0x3F)),
      static_cast<uint8_t>(0x80 | (timestamp & 0x7F)),
      status,
      static_cast<uint8_t>(std::clamp(data1, 0, 127))};
  if(!has_one_data_byte(status))
  {
    packet.push_back(std::clamp(data2, 0, 127));
  }
  return packet;
}

void BleMidiParser::parse(
    const uint8_t* data, std::size_t size, const std::function<void(const MidiMessage&)>& received)
{
  // A message without a status byte uses the status of the previous one (running status)
  uint8_t status = 0;
  // the first byte is the upper part of the timestamps
  std::size_t i = 1;
  while(i < size)
  {
    if(data[i] & 0x80)
    {
      // the lower part of a timestamp comes before each status byte
      i++;
      if(i < size && (data[i] & 0x80))
      {
        const uint8_t next = data[i++];
        if(next >= 0xF8)
        {
          // a clock message does not change the running status
          continue;
        }
        in_sysex = next == 0xF0;
        status = next < 0xF0 ? next : 0;
      }
    }
    if(in_sysex || status == 0)
    {
      while(i < size && !(data[i] & 0x80))
      {
        i++;
      }
      continue;
    }
    const std::size_t length = has_one_data_byte(status) ? 1 : 2;
    uint8_t values[2] = {0, 0};
    std::size_t count = 0;
    while(count < length && i < size && !(data[i] & 0x80))
    {
      values[count++] = data[i++];
    }
    if(count == length)
    {
      auto type = static_cast<MidiType>(status & 0xF0);
      if(type == MIDI_NOTE_ON && values[1] == 0)
      {
        // many instruments end a note this way
        type = MIDI_NOTE_OFF;
      }
      received({type, static_cast<uint8_t>((status & 0x0F) + 1), values[0], values[1]});
    }
  }
}
}
