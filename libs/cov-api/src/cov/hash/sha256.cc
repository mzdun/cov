// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "cov/hash/sha256.hh"
#include <bit>
#include <cstdint>

namespace hash {
	namespace {
		constexpr std::uint32_t K[64] = {
		    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5,
		    0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174,
		    0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da,
		    0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967,
		    0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
		    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070,
		    0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f, 0x682e6ff3,
		    0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2,
		};
	}  // namespace

	sha256::digest_type sha256::on_result() noexcept {
		digest_type result{};
		auto* it = result.data;
		for (auto const word : state_.words)
			l2c(word, it);
		state_ = {};
		return result;
	}

	void sha256::transform(std::byte const* data) noexcept {
		std::uint32_t W[64];
		for (size_t t = 0; t < 16; ++t)
			W[t] = c2l(data);

		for (size_t t = 16; t < 64; ++t) {
			auto const s0 = std::rotr(W[t - 15], 7) ^ std::rotr(W[t - 15], 18) ^ (W[t - 15] >> 3);
			auto const s1 = std::rotr(W[t - 2], 17) ^ std::rotr(W[t - 2], 19) ^ (W[t - 2] >> 10);
			W[t] = W[t - 16] + s0 + W[t - 7] + s1;
		}

		auto [a, b, c, d, e, f, g, h] = state_.words;
		for (size_t t = 0; t < 64; ++t) {
			auto const s1 = std::rotr(e, 6) ^ std::rotr(e, 11) ^ std::rotr(e, 25);
			auto const choice = (e & f) ^ (~e & g);
			auto const temp1 = h + s1 + choice + K[t] + W[t];
			auto const s0 = std::rotr(a, 2) ^ std::rotr(a, 13) ^ std::rotr(a, 22);
			auto const majority = (a & b) ^ (a & c) ^ (b & c);
			auto const temp2 = s0 + majority;

			h = g;
			g = f;
			f = e;
			e = d + temp1;
			d = c;
			c = b;
			b = a;
			a = temp1 + temp2;
		}

		std::uint32_t const working[] = {a, b, c, d, e, f, g, h};
		for (size_t index = 0; index < 8; ++index)
			state_.words[index] += working[index];
	}
}  // namespace hash
