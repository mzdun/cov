// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/hash/match.hh>
#include <cov/hash/md5.hh>
#include <cov/hash/sha1.hh>
#include <cov/hash/sha256.hh>
#include <string>
#include <utility>

using namespace std::literals;

namespace hash {
	namespace {
		unsigned nybble(char c) {
			if (c >= '0' && c <= '9') return static_cast<unsigned>(c - '0');
			if (c >= 'a' && c <= 'f') return static_cast<unsigned>(c - 'a' + 10);
			if (c >= 'A' && c <= 'F') return static_cast<unsigned>(c - 'A' + 10);
			return 16;
		}

		template <typename Digest>
		matching match_(std::string_view hex, git::bytes data) {
			using digest_type = typename Digest::digest_type;
			static constexpr auto digest_byte_size = Digest::digest_byte_size;

			if (hex.size() != digest_byte_size * 2) return matching::none;
			digest_type expected{};
			for (size_t index = 0; index < digest_byte_size; ++index) {
				auto const upper = nybble(hex[index * 2]);
				auto const lower = nybble(hex[index * 2 + 1]);
				if (upper > 15 || lower > 15) return matching::none;
				expected.data[index] = static_cast<std::byte>((upper << 4) | lower);
			}

			// 1. as-is
			if (Digest::once(data) == expected) return matching::exactly;

			{
				// 2. replace \n with \r\n
				Digest calc{};
				auto chars = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};
				auto pos = chars.find('\n');
				while (pos != std::string_view::npos) {
					if (!pos || chars[pos - 1] != '\r') {
						auto const chunk = chars.substr(0, pos);

						if (chunk.size()) calc.update(git::bytes{chunk});
						calc.update(git::bytes{"\r\n"sv});

						chars = chars.substr(pos + 1);
						pos = chars.find('\n');
						continue;
					}
					pos = chars.find('\n', pos + 1);
				}
				if (chars.size()) calc.update(git::bytes{chars});
				if (calc.finalize() == expected) return matching::with_different_newlines;
			}

			{
				// 3. replace \r\n with \n
				Digest calc{};
				auto chars = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};
				auto pos = chars.find("\r\n"sv);
				while (pos != std::string_view::npos) {
					auto const chunk = chars.substr(0, pos);

					if (chunk.size()) calc.update(git::bytes{chunk});
					calc.update(git::bytes{"\n"sv});

					chars = chars.substr(pos + 2);
					pos = chars.find("\r\n"sv);
				}
				if (chars.size()) calc.update(git::bytes{chars});
				if (calc.finalize() == expected) return matching::with_different_newlines;
			}

			return matching::none;
		}
	}  // namespace

	algorithm algorithm_from(std::string_view name) noexcept {
		if (name == "md5"sv) return algorithm::md5;
		if (name == "sha"sv || name == "sha1"sv) return algorithm::sha1;
		if (name == "sha256"sv) return algorithm::sha256;
		return algorithm::unknown;
	}

	std::pair<algorithm, std::string_view> parse_digest(std::string_view digest) noexcept {
		auto const pos = digest.find(':');
		if (pos == std::string_view::npos) {
			return {algorithm::unknown, digest};
		}

		return {algorithm_from(digest.substr(0, pos)), digest.substr(pos + 1)};
	}

	matching match(algorithm type, std::string_view hex, git::bytes data) {
		switch (type) {
			case algorithm::md5:
				return match_<md5>(hex, data);
			case algorithm::sha1:
				return match_<sha1>(hex, data);
			case algorithm::sha256:
				return match_<sha256>(hex, data);
			default:
				break;
		}
		return matching::none;
	}

	matching match(std::string_view digest, git::bytes data) {
		auto const [alg, hex] = parse_digest(digest);
		if (alg == algorithm::unknown) return matching::none;
		return match(alg, hex, data);
	}

	std::string digest_of(algorithm type, git::bytes data) {
		switch (type) {
			case algorithm::md5:
				return "md5:" + md5::once(data).str();
			case algorithm::sha1:
				return "sha1:" + sha1::once(data).str();
			case algorithm::sha256:
				return "sha256:" + sha256::once(data).str();
			default:
				break;
		}
		return {};
	}
}  // namespace hash
