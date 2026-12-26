#include "puara_osc_stream.hpp"

#include "puara_control.hpp"
#include "puara_utils.hpp"

#include <memory>

namespace PuaraAPI
{
static constexpr std::string_view data_start = "<<<";
static constexpr std::string_view data_end = ">>>";

// The size of an OSC packet is a multiple of 4. A message starts with "/", and a bundle
// with "#bundle".
static bool looks_like_osc(std::string_view packet)
{
  return !packet.empty() && packet.size() % 4 == 0 && (packet[0] == '/' || packet[0] == '#');
}

// Programs can send many OSC messages without waiting for the replies
static constexpr UBaseType_t input_queue_length = 64;

bool OscStream::start(const char* task_name)
{
  input_queue = xQueueCreate(input_queue_length, sizeof(Input*));
  if(input_queue == nullptr)
  {
    return false;
  }
  // a WiFi scan needs most of this stack
  createTask<&OscStream::interpret>(this, task_name, 8192);
  return true;
}

void OscStream::send_text(std::string_view text)
{
  std::string line{data_start};
  line.append(text).append(data_end).append("\n");
  write(line, false);
}

void OscStream::send_message(const OSCMessage& message, bool binary)
{
  if(binary)
    write(slip_encode(encode_osc(message)), true);
  else
    send_text(format_osc_text(message));
}

void OscStream::send_error(const std::string& reason, bool binary)
{
  // the address of the request is unknown, so it stays empty
  control.reply_error("", reason, [this, binary](const OSCMessage& reply) { send_message(reply, binary); });
}

bool OscStream::send_osc_packet(std::string_view packet)
{
  if(input_queue == nullptr || !looks_like_osc(packet))
  {
    return false;
  }
  write(slip_encode(packet), true);
  return true;
}

void OscStream::receive_bytes(const char* data, std::size_t length)
{
  for(std::size_t i = 0; i < length; i++)
  {
    const char c = data[i];
    if(in_frame)
    {
      receive_frame_byte(c);
      continue;
    }
    if(c == slip_end)
    {
      // the end byte never appears in text, so a frame starts here
      emit_line();
      in_frame = true;
      continue;
    }
    if(c == '\n' || c == '\r')
    {
      emit_line();
      continue;
    }
    if(c == '\b' || c == '\x7F')
    {
      // most serial monitors send each key as the user types it
      if(!line_buffer.empty())
      {
        line_buffer.pop_back();
      }
      continue;
    }
    if(line_buffer.size() >= PUARA_SERIAL_MAX_LINE)
    {
      // keep discarding until the end of the line
      line_overflow = true;
      continue;
    }
    line_buffer.push_back(c);
  }
  last_byte_tick = xTaskGetTickCount();
}

void OscStream::receive_frame_byte(char c)
{
  if(c == slip_end)
  {
    end_frame();
    return;
  }
  if(c == slip_escape)
  {
    frame_escape = true;
    return;
  }
  if(frame_escape)
  {
    frame_escape = false;
    c = c == slip_escaped_end ? slip_end : c == slip_escaped_escape ? slip_escape : c;
  }
  if(line_buffer.size() >= PUARA_SERIAL_MAX_LINE)
  {
    line_overflow = true;
    return;
  }
  line_buffer.push_back(c);
}

void OscStream::end_frame()
{
  frame_escape = false;
  if(line_buffer.empty())
  {
    // two end bytes in a row, the frame starts at the second one
    return;
  }
  if(line_overflow)
  {
    send_error("message longer than " + std::to_string(PUARA_SERIAL_MAX_LINE) + " bytes", true);
    line_buffer.clear();
    line_overflow = false;
    in_frame = false;
    return;
  }
  if(!looks_like_osc(line_buffer))
  {
    // Not an OSC packet, so an end byte was lost and this one starts the next frame
    send_error("invalid OSC packet", true);
    line_buffer.clear();
    return;
  }
  in_frame = false;
  enqueue(std::move(line_buffer), true);
  line_buffer.clear();
}

void OscStream::check_frame_timeout()
{
  if(!in_frame
     || (xTaskGetTickCount() - last_byte_tick) < pdMS_TO_TICKS(PUARA_SERIAL_FRAME_TIMEOUT_MS))
  {
    return;
  }
  if(!line_buffer.empty())
  {
    send_error("incomplete OSC packet", true);
  }
  line_buffer.clear();
  line_overflow = false;
  frame_escape = false;
  in_frame = false;
}

void OscStream::emit_line()
{
  if(line_overflow)
  {
    send_error("message longer than " + std::to_string(PUARA_SERIAL_MAX_LINE) + " bytes", false);
    line_buffer.clear();
    line_overflow = false;
    return;
  }
  if(line_buffer.empty())
  {
    // empty line, such as the "\n" of a "\r\n" line ending
    return;
  }

  enqueue(std::move(line_buffer), false);
  line_buffer.clear();
}

void OscStream::enqueue(std::string&& data, bool binary)
{
  auto* input = new Input{std::move(data), binary};
  // The monitor task must not wait here. The Arduino serial driver holds only 256 bytes, and
  // the bytes that arrive when it is full are lost.
  if(xQueueSend(input_queue, &input, 0) != pdTRUE)
  {
    send_error("too many pending messages", binary);
    delete input;
  }
}

void OscStream::interpret()
{
  while(true)
  {
    Input* received = nullptr;
    if(xQueueReceive(input_queue, &received, portMAX_DELAY) != pdTRUE)
    {
      continue;
    }
    const std::unique_ptr<Input> input{received};
    if(input->binary)
      handle_packet(input->data);
    else
      handle_line(input->data);
  }
}

void OscStream::handle_packet(const std::string& packet)
{
  const auto messages = decode_osc(packet);
  if(!messages)
  {
    send_error("invalid OSC packet", true);
    return;
  }
  for(const auto& message : *messages)
  {
    control.handle(message, [this](const OSCMessage& reply) { send_message(reply, true); });
  }
}

void OscStream::handle_line(const std::string& line)
{
  if(line.find_first_not_of(" \t") == std::string::npos)
  {
    return;
  }
  const auto message = parse_osc_text(line);
  if(!message)
  {
    send_error("expected an OSC message, for example /*/ping", false);
    return;
  }
  control.handle(*message, [this](const OSCMessage& reply) { send_message(reply, false); });
}
}
