// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/encoding.hh>
#include <string>
#include <string_view>
#include "encoding_impl.hh"

namespace cov {
	using namespace std::literals;

	namespace {
		constexpr auto replacement = "\xEF\xBF\xBD"sv;

		struct sequence {
			size_t length{};
			bool valid{};
		};

		// The first character of a non-empty text. If it is not valid, the length
		// covers the bytes, which could still start a valid one.
		sequence next_char(std::string_view text) noexcept {
			auto const at = [text](size_t index) { return static_cast<unsigned char>(text[index]); };

			auto const lead = at(0);
			if (lead < 0x80) return {1, true};
			if (lead < 0xC2 || lead > 0xF4) return {1, false};

			size_t const length = lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
			// overlong forms, surrogates and anything above U+10FFFF
			unsigned char low = lead == 0xE0 ? 0xA0 : lead == 0xF0 ? 0x90 : 0x80;
			unsigned char high = lead == 0xED ? 0x9F : lead == 0xF4 ? 0x8F : 0xBF;

			for (size_t index = 1; index < length; ++index) {
				if (index == text.size() || at(index) < low || at(index) > high) return {index, false};
				low = 0x80;
				high = 0xBF;
			}
			return {length, true};
		}

		std::string replace_invalid(std::string_view text) {
			std::string result{};
			result.reserve(text.size());
			while (!text.empty()) {
				auto const [length, valid] = next_char(text);
				result.append(valid ? text.substr(0, length) : replacement);
				text.remove_prefix(length);
			}
			return result;
		}

		constexpr char lower(char c) noexcept { return c >= 'A' && c <= 'Z' ? static_cast<char>(c - 'A' + 'a') : c; }

		bool names_utf8(std::string_view encoding) noexcept {
			auto const same = [](char lhs, char rhs) { return lower(lhs) == rhs; };
			return std::ranges::equal(encoding, "utf-8"sv, same) || std::ranges::equal(encoding, "utf8"sv, same);
		}

		// The name comes from a commit, so it can be anything. Both iconv and ICU
		// have options, which could be added to the name, and both look for the
		// files with converters, so do not let any '/' or ',' through.
		bool is_safe_name(std::string_view encoding) noexcept {
			return !encoding.empty() && encoding.size() < 64 && std::ranges::all_of(encoding, [](char c) {
				auto const letter = lower(c);
				return (letter >= 'a' && letter <= 'z') || (c >= '0' && c <= '9') || "-_.:+()"sv.contains(c);
			});
		}
	}  // namespace

	bool is_utf8(std::string_view text) noexcept {
		while (!text.empty()) {
			auto const [length, valid] = next_char(text);
			if (!valid) return false;
			text.remove_prefix(length);
		}
		return true;
	}

	std::string to_utf8(std::string_view text, std::string_view encoding) {
		if (!text.empty() && !names_utf8(encoding) && is_safe_name(encoding)) {
			auto const converted = platform::to_utf8(text, std::string{encoding});
			if (converted) return replace_invalid(*converted);
		}
		return replace_invalid(text);
	}
}  // namespace cov
