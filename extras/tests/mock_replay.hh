// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <fmt/format.h>
#include <cov/app/path.hh>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>

namespace mock {
	// Turns a path into the inside of a JSON string, so a Windows path with
	// backslashes survives being pasted into a JSON document.
	inline std::string json_escaped(std::filesystem::path const& path) {
		std::string result{};
		for (auto c : cov::app::get_u8path(path)) {
			if (c == '\\' || c == '"') result.push_back('\\');
			result.push_back(c);
		}
		return result;
	}

	// Prints the contents of a staged input file (a fake .gcno, a fake
	// executable) to stdout, as if it was the tool's output for that file.
	// Every "$DIR/relative/path" in the file, up to the closing quote, becomes
	// the normalized, absolute path of relative/path as seen from the file's
	// directory, so the test data can name sources relative to where it was
	// staged and still get the absolute paths a real tool would print.
	inline bool replay(std::string_view tool, std::filesystem::path const& input) {
		std::ifstream in{input, std::ios::binary};
		if (!in) {
			fmt::print(stderr, "{}: cannot open {}\n", tool, cov::app::get_u8path(input));
			return false;
		}
		std::string text{std::istreambuf_iterator<char>{in}, std::istreambuf_iterator<char>{}};

		static constexpr auto token = std::string_view{"$DIR"};
		std::error_code ec{};
		auto const dir = std::filesystem::absolute(input, ec).parent_path();
		for (auto pos = text.find(token); pos != std::string::npos;) {
			auto end = text.find('"', pos);
			if (end == std::string::npos) end = text.size();
			auto rel = std::string_view{text}.substr(pos + token.size(), end - pos - token.size());
			while (!rel.empty() && rel.front() == '/')
				rel.remove_prefix(1);
			auto path = (dir / cov::app::make_u8path(rel)).lexically_normal();
			path.make_preferred();
			auto const replacement = json_escaped(path);
			text.replace(pos, end - pos, replacement);
			pos = text.find(token, pos + replacement.size());
		}

		std::fwrite(text.data(), 1, text.size(), stdout);
		if (text.empty() || text.back() != '\n') std::fputc('\n', stdout);
		return true;
	}
}  // namespace mock
