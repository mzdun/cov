// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/git2/bytes.hh>
#include <cstdint>
#include <limits>
#include <string>

// Binary payloads are little-endian uint32_t's, regardless of the machine
namespace cov::io {
	inline constexpr auto u32_size = sizeof(std::uint32_t);

	// The caller checks, if there is enough data
	inline std::uint32_t get_u32(git::bytes data, size_t index) noexcept {
		auto const* ptr = data.data() + index * u32_size;
		std::uint32_t result{};
		for (size_t byte = 0; byte < u32_size; ++byte)
			result |= std::to_integer<std::uint32_t>(ptr[byte]) << (8 * byte);
		return result;
	}

	inline void put_u32(std::string& out, std::uint32_t value) {
		for (size_t byte = 0; byte < u32_size; ++byte)
			out.push_back(static_cast<char>((value >> (8 * byte)) & 0xFF));
	}

	inline constexpr bool fits_u32(size_t value) noexcept { return value <= std::numeric_limits<std::uint32_t>::max(); }
}  // namespace cov::io
