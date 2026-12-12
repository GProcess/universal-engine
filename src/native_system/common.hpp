#pragma once

#include <universal/native_system_provider.hpp>

#include <cstddef>
#include <cstdint>
#include <expected>
#include <new>
#include <string_view>
#include <utility>

namespace universal::native_system {

inline constexpr std::size_t topology_limit = 1'048'576;

inline std::unexpected<Error> fail(ErrorCode code = ErrorCode::unavailable) {
    return std::unexpected(Error{code});
}

template <typename Read, typename Validator>
auto read_section(std::string_view operation, Read read, Validator validate) -> decltype(read()) {
    auto result = [&]() -> decltype(read()) {
        try {
            auto measurement = read();
            if (measurement) {
                if (auto validity = validate(*measurement); !validity) {
                    return std::unexpected(std::move(validity).error());
                }
            }
            return measurement;
        } catch (const std::bad_alloc&) {
            return fail(ErrorCode::resource_exhausted);
        }
    }();
    if (!result && result.error().operation().empty()) {
        (void)result.error().try_set_operation(operation);
    }
    return result;
}

template <typename Provider> Result<std::unique_ptr<SystemProvider>> make_provider() {
    try {
        return std::make_unique<Provider>();
    } catch (const std::bad_alloc&) {
        return fail(ErrorCode::resource_exhausted);
    }
}

inline bool valid_text(std::string_view value) {
    if (value.empty()) {
        return false;
    }
    for (std::size_t offset = 0; offset < value.size();) {
        auto lead = static_cast<unsigned char>(value[offset++]);
        std::uint32_t point = lead;
        std::uint32_t minimum = 0;
        std::size_t trailing = 0;
        if (lead >= 0xC2 && lead <= 0xDF) {
            point = lead & 0x1F;
            minimum = 0x80;
            trailing = 1;
        } else if (lead >= 0xE0 && lead <= 0xEF) {
            point = lead & 0x0F;
            minimum = 0x800;
            trailing = 2;
        } else if (lead >= 0xF0 && lead <= 0xF4) {
            point = lead & 0x07;
            minimum = 0x10000;
            trailing = 3;
        } else if (lead >= 0x80) {
            return false;
        }
        if (value.size() - offset < trailing) {
            return false;
        }
        for (std::size_t i = 0; i < trailing; ++i) {
            auto next = static_cast<unsigned char>(value[offset++]);
            if ((next & 0xC0) != 0x80) {
                return false;
            }
            point = (point << 6) | (next & 0x3F);
        }
        if (point < minimum || point < 0x20 || (point >= 0x7F && point <= 0x9F) ||
            (point >= 0xD800 && point <= 0xDFFF) || point > 0x10FFFF) {
            return false;
        }
    }
    return true;
}

} // namespace universal::native_system
