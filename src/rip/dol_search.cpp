// SPDX-License-Identifier: MIT

// The search for functions by their signatures and the readers of a main.dol's words (see dol_search.h).

#include "rip/dol_search.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <optional>
#include <span>
#include <vector>

#include "ntdlib/dol.h"
#include "ntdlib/ppc/branch.h"
#include "ntdlib/ppc/load_address.h"
#include "ntdlib/ppc/signatures.h"
#include "xsflib/bytes.h"

namespace wsf::rip
{

std::optional<std::vector<uint32_t>> FindFunctions(const ntdlib::Dol& dol, std::span<const uint32_t> addresses,
                                                   std::span<const FunctionSignature> signatures)
{
    // The places whose code matches each function's signature.
    std::vector<std::vector<uint32_t>> places(addresses.size());
    for (const ntdlib::Dol::Section& section : dol.Sections())
    {
        for (std::size_t at = 0; at + 4 <= section.data.size(); at += 4)
        {
            const uint32_t word = xsflib::LoadBe32(&section.data[at]);
            for (std::size_t i = 0; i < addresses.size(); i++)
            {
                const FunctionSignature& signature = signatures[i];
                if (ntdlib::ppc::MaskedWord(word, signature.constants) == signature.first &&
                    at + signature.size <= section.data.size() &&
                    ntdlib::ppc::MaskedHash(section.data.subspan(at, signature.size), signature.constants) ==
                        signature.hash)
                {
                    places[i].push_back(section.address + static_cast<uint32_t>(at));
                }
            }
        }
    }

    // How far each function that matched once moved.
    std::vector<std::optional<int64_t>> moved(addresses.size());
    for (std::size_t i = 0; i < addresses.size(); i++)
    {
        if (places[i].empty())
        {
            return std::nullopt;
        }

        if (places[i].size() == 1)
        {
            moved[i] = int64_t{places[i][0]} - addresses[i];
        }
    }

    std::vector<uint32_t> found(addresses.size());
    for (std::size_t i = 0; i < addresses.size(); i++)
    {
        // A function that matched in several places moved as far as the nearest function that matched once.
        const uint32_t address = addresses[i];
        const auto distance = [addresses, address](std::size_t k)
        {
            return std::abs(int64_t{addresses[k]} - address);
        };

        std::optional<std::size_t> nearest;
        for (std::size_t j = 0; j < addresses.size(); j++)
        {
            if (moved[j] && (!nearest || distance(j) < distance(*nearest)))
            {
                nearest = j;
            }
        }
        if (!nearest)
        {
            return std::nullopt;
        }

        const int64_t offset = moved[i] ? *moved[i] : *moved[*nearest];
        const auto place = std::find(places[i].begin(), places[i].end(), static_cast<uint32_t>(address + offset));
        if (place == places[i].end())
        {
            return std::nullopt;
        }

        found[i] = *place;
    }

    return found;
}

std::optional<uint32_t> WordAt(const ntdlib::Dol& dol, uint32_t address)
{
    const std::span<const uint8_t> bytes = dol.At(address);
    if (bytes.size() < 4)
    {
        return std::nullopt;
    }

    return xsflib::LoadBe32(bytes.data());
}

std::optional<uint32_t> CallAt(const ntdlib::Dol& dol, uint32_t address)
{
    const std::optional<uint32_t> word = WordAt(dol, address);

    return word ? ntdlib::ppc::CallTarget(address, *word) : std::nullopt;
}

std::optional<uint32_t> SmallDataBase(const ntdlib::Dol& dol, uint32_t reg)
{
    for (uint32_t i = 0; i < 400; i++)
    {
        const std::optional<uint32_t> callee = CallAt(dol, dol.Entry() + 4 * i);
        for (uint32_t j = 0; callee && j < 40; j++)
        {
            const std::optional<uint32_t> high = WordAt(dol, *callee + 4 * j);
            const std::optional<uint32_t> low = WordAt(dol, *callee + 4 * j + 4);
            if (!high || !low)
            {
                break;
            }

            if (const std::optional<uint32_t> base = ntdlib::ppc::LoadedAddress(*high, *low, reg))
            {
                return base;
            }
        }
    }

    return std::nullopt;
}

} // namespace wsf::rip
