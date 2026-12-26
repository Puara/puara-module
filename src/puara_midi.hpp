#pragma once
#include "puara_config.hpp"

#include <cstddef>
#include <cstdint>
#include <functional>
#include <vector>

namespace PuaraAPI
{
// Packet of Bluetooth MIDI that holds one message. The timestamp is in milliseconds. The
// functions of the module limit the channel and the data to their ranges.
std::vector<uint8_t> encode_ble_midi(MidiType type, int channel, int data1, int data2, uint32_t timestamp);

// Reads the messages in the packets of Bluetooth MIDI. It skips the system messages (clock,
// start, stop, and SysEx, for example).
struct BleMidiParser
{
  void parse(const uint8_t* data, std::size_t size, const std::function<void(const MidiMessage&)>& received);

  // a SysEx message can continue in the next packets
  bool in_sysex = false;
};
}
