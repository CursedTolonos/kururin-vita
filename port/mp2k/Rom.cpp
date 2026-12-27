#include "Rom.hpp"
#include <stdexcept>
Rom Rom::LoadFromBufferRef(std::span<uint8_t> buffer) {
    if (buffer.size() < 0xc0) throw std::invalid_argument("ROM too small");
    Rom rom;
    rom.romData = buffer;
    return rom;
}
