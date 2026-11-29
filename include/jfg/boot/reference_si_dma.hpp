#pragma once

// Independently authored bounded corrected-Mupen SI/PIF profile. The phased
// probe qualifies immediate 64-byte copies, status=0 while awaiting completion,
// status=0x1000 on completion, and a 2304-Count interrupt delay. Controller
// status and pad-read packets, plus accessory (Controller/Rumble Pak) reads and
// writes answered as a controller with no accessory inserted: the data CRC is
// inverted and the status packet reports no pak, so libultra returns
// PFS_ERR_NOPACK. Other protocols fail atomically.
#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include "jfg/runtime/cic_nus_6105.hpp"
#include "jfg/runtime/controller_ports.hpp"

namespace jfg::boot {
class ReferenceSiDma final {
public:
  void sample(std::uint16_t buttons, std::int8_t x, std::int8_t y, bool connected) {
    pads_[0]={buttons,x,y,connected};
  }
  void sample(const std::array<jfg::ControllerPortSample,4>& pads) { pads_=pads; }
  [[nodiscard]] std::optional<std::uint32_t> read(std::uint32_t offset) const {
    switch (offset) {
    case 0: return dram_;
    case 4: return read_address_;
    case 16: return write_address_;
    case 24: return interrupt_ ? 0x1000U : 0U;
    default: return std::nullopt;
    }
  }
  // A native input adapter may supply the live sample at SDK consumption.
  // Authorize only a completed, unmodified standard controller response.
  [[nodiscard]] bool has_controller_reply(std::span<const std::uint8_t> ram) const {
    if (!reply_dram_ || deadline_ || *reply_dram_>ram.size() || ram.size()-*reply_dram_<64) return false;
    for (unsigned i=0;i<64;++i)
      if (ram[(*reply_dram_+i)^3U]!=pif_[i]) return false;
    return true;
  }
  bool refresh_controller_reply(const std::array<jfg::ControllerPortSample,4>& ports,
                                std::span<std::uint8_t> ram) {
    if (!has_controller_reply(ram)) return false;
    for (unsigned port=0;port<ports.size();++port) {
      const unsigned pos=reply_offsets_[port];
      if (!pos) continue;
      // The completed bus transaction owns presence and errors. A device
      // unplugged since then contributes neutral input until the next poll.
      const auto pad=ports[port].connected ? ports[port] : jfg::ControllerPortSample{};
      const std::array<std::uint8_t,4> bytes{std::uint8_t(pad.buttons>>8U),
          std::uint8_t(pad.buttons),std::uint8_t(pad.x),std::uint8_t(pad.y)};
      for (unsigned j=0;j<bytes.size();++j) {
        pif_[pos+j]=bytes[j];
        ram[(*reply_dram_+pos+j)^3U]=bytes[j];
      }
    }
    reply_dram_.reset();
    return true;
  }
  bool boot_command(std::uint64_t count) {
    if (deadline_ || count > UINT64_MAX - 2304U) return false;
    reply_dram_.reset();
    deadline_ = count + 2304U;
    return true;
  }
  bool write(std::uint32_t offset, std::uint32_t value, std::uint64_t count,
             std::span<std::uint8_t> rdram) {
    if (offset == 0) { dram_ = value; return true; }
    if (offset == 24) { interrupt_ = false; return true; }
    if ((offset != 4 && offset != 16) || value != 0x1fc007c0U ||
        (dram_ & 3U) != 0U || dram_ > rdram.size() || 64U > rdram.size() - dram_ ||
        count > UINT64_MAX - 2304U) return false;
    std::array<std::uint8_t,4> offsets{};
    auto ram = pif_;
    auto controller = controller_;
    if (offset == 16) {
      for (unsigned i = 0; i < 64; ++i) ram[i] = rdram[(dram_ + i) ^ 3U];
      if (ram[63] > 2U) return false;
      controller = ram[63] == 1U;
      if (controller && !packets(ram, false)) return false;
      if (ram[63] == 2U && !jfg::process_cic_nus_6105_challenge(ram)) return false;
      ram[63] = 0;
    } else {
      if (controller && !packets(ram, true, &offsets)) return false;
      for (unsigned i = 0; i < 64; ++i) rdram[(dram_ + i) ^ 3U] = ram[i];
    }
    reply_dram_.reset();
    if (offset==4 && (offsets[0] || offsets[1] || offsets[2] || offsets[3])) {
      reply_dram_=dram_; reply_offsets_=offsets;
    }
    pif_ = ram;
    controller_ = controller;
    if (offset == 4) read_address_ = value; else write_address_ = value;
    // Back-to-back DMAs still perform each copy/PIF operation immediately.
    // The reference coalesces their completion into the first pending SI
    // event (all four read/write pairs qualified independently).
    if (!deadline_) deadline_ = count + 2304U;
    ++transfers_;
    return true;
  }
  void advance(std::uint64_t count) {
    if (deadline_ && count >= *deadline_) { deadline_.reset(); interrupt_ = true; }
  }
  [[nodiscard]] bool interrupt() const { return interrupt_; }
  [[nodiscard]] std::optional<std::uint64_t> deadline() const { return deadline_; }
  [[nodiscard]] std::uint64_t transfers() const { return transfers_; }
  [[nodiscard]] const std::array<std::uint8_t, 64>& pif() const { return pif_; }
  // libultra __osContDataCrc: CRC-8 (generator 0x85) over the 32-byte block
  // followed by eight zero bits.
  [[nodiscard]] static std::uint8_t accessory_data_crc(const std::uint8_t* data) noexcept {
    unsigned crc = 0U;
    for (unsigned byte = 0U; byte <= 32U; ++byte) {
      for (unsigned bit = 8U; bit-- > 0U;) {
        const unsigned carry = (crc & 0x80U) != 0U ? 0x85U : 0U;
        const unsigned input = byte < 32U ? (data[byte] >> bit) & 1U : 0U;
        crc = (((crc << 1U) | input) & 0xffU) ^ carry;
      }
    }
    return static_cast<std::uint8_t>(crc);
  }
private:
  bool packets(std::array<std::uint8_t, 64>& ram, bool reply,
               std::array<std::uint8_t,4>* offsets=nullptr) const {
    unsigned cursor = 0, channel = 0, commands = 0;
    while (cursor < 63) {
      const unsigned tx = ram[cursor];
      if (tx == 0xfe) return commands != 0U;
      if (tx == 0xff) { ++cursor; continue; }
      if (tx == 0) { ++cursor; ++channel; continue; }
      if (channel >= 4 || cursor + 2U + tx > 63U) return false;
      const unsigned rx = ram[cursor + 1] & 0x3fU;
      const auto command = ram[cursor + 2];
      const bool status = tx == 1U && rx == 3U && (command == 0 || command == 0xff);
      const bool buttons = tx == 1U && rx == 4U && command == 1;
      // CONT_CMD_READ_PAK / CONT_CMD_WRITE_PAK with libultra's fixed sizes.
      const bool accessory_read = tx == 3U && rx == 33U && command == 2;
      const bool accessory_write = tx == 35U && rx == 1U && command == 3;
      if (cursor + 2U + tx + rx > 63U ||
          !(status || buttons || accessory_read || accessory_write)) return false;
      const auto& pad=pads_[channel];
      const bool connected = pad.connected;
      ram[cursor + 1] = static_cast<std::uint8_t>(rx | (connected ? 0U : 0x80U));
      if (connected && reply) {
        const unsigned at = cursor + 2U + tx; // First reply byte.
        if (status) {
          ram[at] = 5; ram[at + 1] = 0; ram[at + 2] = 0;
        } else if (buttons) {
          if (offsets) (*offsets)[channel]=static_cast<std::uint8_t>(at);
          ram[at] = static_cast<std::uint8_t>(pad.buttons >> 8);
          ram[at + 1] = static_cast<std::uint8_t>(pad.buttons);
          ram[at + 2] = static_cast<std::uint8_t>(pad.x);
          ram[at + 3] = static_cast<std::uint8_t>(pad.y);
        } else if (accessory_read) {
          // No accessory: zero data with an inverted data CRC.
          for (unsigned i = 0U; i < 32U; ++i) ram[at + i] = 0;
          ram[at + 32U] = static_cast<std::uint8_t>(accessory_data_crc(&ram[at]) ^ 0xffU);
        } else {
          // The write reply carries the CRC of the written block, inverted.
          ram[at] = static_cast<std::uint8_t>(accessory_data_crc(&ram[cursor + 5U]) ^ 0xffU);
        }
      }
      cursor += 2U + tx + rx; ++channel; ++commands;
    }
    return false;
  }
  std::optional<std::uint32_t> reply_dram_;
  std::array<std::uint8_t,4> reply_offsets_{};
  std::array<std::uint8_t, 64> pif_{};
  std::optional<std::uint64_t> deadline_;
  std::uint32_t dram_ = 0, read_address_ = 0, write_address_ = 0;
  std::uint64_t transfers_ = 0;
  std::array<jfg::ControllerPortSample,4> pads_{{{0,0,0,true},{},{},{}}};
  bool controller_ = false, interrupt_ = false;
};
} // namespace jfg::boot
