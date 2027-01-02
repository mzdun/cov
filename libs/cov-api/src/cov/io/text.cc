// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "text.hh"
#include <fmt/format.h>
#include <git2/oid.h>
#include <algorithm>
#include <chrono>
#include <cov/report.hh>
#include <iterator>
#include <string>
#include <utility>

namespace cov::io::text {
	using namespace std::literals;

	namespace {
		constexpr bool is_control(char c) noexcept { return static_cast<unsigned char>(c) < 0x20; }

		constexpr bool is_hex(char c) noexcept { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'f'); }

		constexpr unsigned from_hex(char c) noexcept {
			return static_cast<unsigned>(c <= '9' ? c - '0' : c - 'a' + 10);
		}

		// Only these have a short form; '/' is never escaped
		constexpr std::pair<char, char> escapes[] = {
		    {'"', '"'}, {'\\', '\\'}, {'b', '\b'}, {'f', '\f'}, {'n', '\n'}, {'r', '\r'}, {'t', '\t'},
		};

		bool needs_json(std::string_view name) {
			return name.starts_with('"') || std::any_of(name.begin(), name.end(), is_control);
		}

		// Accepts only the escapes put_json_string could write; the caller
		// checks, if each of them was needed
		std::optional<std::string> parse_json_string(std::string_view text) {
			if (text.size() < 2 || text.front() != '"' || text.back() != '"') return std::nullopt;
			text = text.substr(1, text.size() - 2);

			std::string result{};
			result.reserve(text.size());
			while (!text.empty()) {
				auto const c = text.front();
				text.remove_prefix(1);
				if (c != '\\') {
					result.push_back(c);
					continue;
				}

				if (text.empty()) return std::nullopt;
				auto const kind = text.front();
				text.remove_prefix(1);

				if (kind == 'u') {
					if (text.size() < 4 || !text.starts_with("00"sv) || !is_hex(text[2]) || !is_hex(text[3]))
						return std::nullopt;
					result.push_back(static_cast<char>(from_hex(text[2]) << 4 | from_hex(text[3])));
					text.remove_prefix(4);
					continue;
				}

				auto const it = std::find_if(std::begin(escapes), std::end(escapes),
				                             [kind](auto const& pair) { return pair.first == kind; });
				if (it == std::end(escapes)) return std::nullopt;
				result.push_back(it->second);
			}
			return result;
		}
	}  // namespace

	std::optional<git::oid> parse_oid(std::string_view text, git_oid_t type) {
		if (text.size() != git::hex_size(type) || !std::all_of(text.begin(), text.end(), is_hex)) return std::nullopt;
		auto const result = git::oid::from(text, type);
		if (result.is_zero()) return std::nullopt;
		return result;
	}

	git::oid parse_optional_oid(std::optional<std::string_view> const& text, git_oid_t type, bool& valid) {
		if (!text) return {};
		auto const result = parse_oid(*text, type);
		if (!result) valid = false;
		return result.value_or(git::oid{});
	}

	std::optional<git::oid> parse_hits(std::string_view text, git_oid_t type) {
		if (!text.starts_with(hits_prefix)) return std::nullopt;
		return parse_oid(text.substr(hits_prefix.size()), type);
	}

	std::string hits_to_string(git::oid_view hits) { return std::string{hits_prefix} + hits.str(); }

	std::optional<sys_seconds> parse_time(std::string_view text) {
		auto const value = parse_number<std::uint64_t>(text);
		if (!value || !std::in_range<std::int64_t>(*value)) return std::nullopt;
		return sys_seconds{std::chrono::seconds{static_cast<std::int64_t>(*value)}};
	}

	std::optional<std::string> time_to_string(sys_seconds time) {
		auto const value = time.time_since_epoch().count();
		if (value < 0) return std::nullopt;
		return std::to_string(value);
	}

	bool is_valid_props(std::string_view text) {
		return !text.empty() && cov::report::builder::normalize(text) == text;
	}

	std::optional<v1::coverage_stats> parse_stats(std::string_view text) {
		v1::coverage_stats result{};

		struct field {
			std::uint32_t& value;
			std::string_view separator;
		};
		field const fields[] = {
		    {result.lines_total, ", "sv},       {result.lines.relevant, " "sv},     {result.lines.visited, ", "sv},
		    {result.functions.relevant, " "sv}, {result.functions.visited, ", "sv}, {result.branches.relevant, " "sv},
		    {result.branches.visited, {}},
		};

		for (auto const& [value, separator] : fields) {
			auto const length = separator.empty() ? text.size() : text.find(separator);
			if (length == std::string_view::npos) return std::nullopt;
			auto const number = parse_number<std::uint32_t>(text.substr(0, length));
			if (!number) return std::nullopt;
			value = *number;
			text.remove_prefix(length + separator.size());
		}

		return result;
	}

	std::string to_string(v1::coverage_stats const& stats) {
		return fmt::format("{}, {} {}, {} {}, {} {}", stats.lines_total, stats.lines.relevant, stats.lines.visited,
		                   stats.functions.relevant, stats.functions.visited, stats.branches.relevant,
		                   stats.branches.visited);
	}

	void put_json_string(std::string& out, std::string_view value) {
		static constexpr auto digits = "0123456789abcdef"sv;

		out.push_back('"');
		for (auto const c : value) {
			auto const it = std::find_if(std::begin(escapes), std::end(escapes),
			                             [c](auto const& pair) { return pair.second == c; });
			if (it != std::end(escapes)) {
				out.push_back('\\');
				out.push_back(it->first);
			} else if (is_control(c)) {
				auto const code = static_cast<unsigned char>(c);
				out.append("\\u00"sv);
				out.push_back(digits[code >> 4]);
				out.push_back(digits[code & 0xF]);
			} else {
				out.push_back(c);
			}
		}
		out.push_back('"');
	}

	std::optional<std::string> parse_name(std::string_view text) {
		if (!text.starts_with('"')) {
			if (needs_json(text)) return std::nullopt;
			return std::string{text};
		}

		auto result = parse_json_string(text);
		if (!result) return std::nullopt;

		std::string expected{};
		put_name(expected, *result);
		if (expected != text) return std::nullopt;
		return result;
	}

	void put_name(std::string& out, std::string_view name) {
		if (needs_json(name))
			put_json_string(out, name);
		else
			out.append(name);
	}

	void put_line(std::string& out, std::string_view key, std::string_view value) {
		out.append(key).append(" "sv).append(value).append("\n"sv);
	}
}  // namespace cov::io::text
