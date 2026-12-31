// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <algorithm>
#include <array>
#include <charconv>
#include <concepts>
#include <cov/git2/bytes.hh>
#include <cov/git2/oid.hh>
#include <cov/io/types.hh>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <system_error>

// Equal contents must have equal ids, so there is only one way to write each of
// the values and the parsers reject any other.
namespace cov::io::text {
	// No leading zeros and no signs
	template <std::unsigned_integral Int>
	std::optional<Int> parse_number(std::string_view text) {
		if (text.empty() || (text.size() > 1 && text.front() == '0')) return std::nullopt;

		Int result{};
		auto const end = text.data() + text.size();
		auto const [ptr, err] = std::from_chars(text.data(), end, result);
		if (ptr != end || err != std::errc{}) return std::nullopt;
		return result;
	}

	// Lowercase digits only; there is no "zero" id
	std::optional<git::oid> parse_oid(std::string_view text);

	std::optional<v1::coverage_stats> parse_stats(std::string_view text);
	std::string to_string(v1::coverage_stats const& stats);

	void put_json_string(std::string& out, std::string_view value);

	// Written as it is, unless it would not fit in a line, or would look like a
	// JSON string
	std::optional<std::string> parse_name(std::string_view text);
	void put_name(std::string& out, std::string_view name);

	// "{key} {value}\n"
	void put_line(std::string& out, std::string_view key, std::string_view value);

	// Splits a payload, where every line ends with a "\n", including the last one
	class line_reader {
	public:
		explicit line_reader(git::bytes payload) noexcept
		    : rest_{reinterpret_cast<char const*>(payload.data()), payload.size()} {}

		bool empty() const noexcept { return rest_.empty(); }

		// Nothing, if the "\n" is missing
		std::optional<std::string_view> next() noexcept {
			auto const pos = rest_.find('\n');
			if (pos == std::string_view::npos) return std::nullopt;
			auto const line = rest_.substr(0, pos);
			rest_.remove_prefix(pos + 1);
			return line;
		}

	private:
		std::string_view rest_{};
	};

	// Values of the keys found, from lines of "{key} {value}\n". The keys known
	// must be in the order given and without any repetitions; keys not on the
	// list were added after this code was written and are skipped.
	template <size_t Count>
	std::optional<std::array<std::optional<std::string_view>, Count>> read_keys(git::bytes payload,
	                                                                            std::string_view const (&keys)[Count]) {
		std::array<std::optional<std::string_view>, Count> result{};
		size_t next_key = 0;

		line_reader lines{payload};
		while (!lines.empty()) {
			auto const line = lines.next();
			if (!line) return std::nullopt;

			auto const space = line->find(' ');
			auto const key = line->substr(0, space);
			if (key.empty()) return std::nullopt;

			auto const it = std::find(std::begin(keys), std::end(keys), key);
			if (it == std::end(keys)) continue;

			auto const index = static_cast<size_t>(it - std::begin(keys));
			if (index < next_key || space == std::string_view::npos) return std::nullopt;
			result[index] = line->substr(space + 1);
			next_key = index + 1;
		}

		return result;
	}
}  // namespace cov::io::text
