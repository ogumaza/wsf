// SPDX-License-Identifier: MIT

// The search for a game's functions in the main.dol of another release, by their signatures (FunctionSignature), and
// the readers of a main.dol's words: a word, a call's target and the base of a small data area.

#pragma once

#include <cstdint>
#include <optional>
#include <span>
#include <vector>

#include "ntdlib/dol.h"

#include "rip/profiles.h"

namespace wsf::rip
{

// A word of PowerPC code: blr.
inline constexpr uint32_t kBlr = 0x4e800020;

// Finds functions of another main.dol in `dol` by their signatures: for each address in `addresses`, the place in `dol`
// of the function with the signature at the same index in `signatures`. A small function can match in several places.
// The functions of a library move together. The offset of the nearest function that matched once therefore picks the
// place. Returns the places, or nothing if a function isn't there.
std::optional<std::vector<uint32_t>> FindFunctions(const ntdlib::Dol& dol, std::span<const uint32_t> addresses,
                                                   std::span<const FunctionSignature> signatures);

// The word at the load address `address` in `dol`, if a section contains all four bytes.
std::optional<uint32_t> WordAt(const ntdlib::Dol& dol, uint32_t address);

// The function that the word at `address` in `dol` calls, if it's a relative bl.
std::optional<uint32_t> CallAt(const ntdlib::Dol& dol, uint32_t address);

// The base of a small data area: the address that CodeWarrior's start-up code loads into `reg`, r2 or r13. The entry
// point calls __init_registers, and __init_registers loads both registers with lis, then ori or addi. Returns nothing
// if none of the functions that the entry point's first 400 words call does that in its first 40 words.
std::optional<uint32_t> SmallDataBase(const ntdlib::Dol& dol, uint32_t reg);

} // namespace wsf::rip
