// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <algorithm>
#include <cov/hash/hash.hh>
#include <cstdint>

namespace hash {
	struct sha256 : basic_hash<sha256, 64, 32, endian::big> {
		sha256() = default;

		void transform(std::byte const* block) noexcept;
		digest_type on_result() noexcept;

	private:
		struct state {
			std::uint32_t words[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a,
			                          0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
		};
		state state_{};
	};
}  // namespace hash
