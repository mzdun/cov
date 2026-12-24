// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include "mock_replay.hh"

namespace {
	std::optional<std::string> env(char const* name) {
#ifdef _WIN32
		char* value{};
		size_t length{};
		if (_dupenv_s(&value, &length, name) || !value) return std::nullopt;
		std::string result{value};
		free(value);
		return result;
#else
		auto const value = std::getenv(name);
		if (!value) return std::nullopt;
		return value;
#endif
	}
}  // namespace

int main(int argc, char* argv[]) {
	fmt::print(stderr,
	           "Inside llvm-cov mock\n"
	           "arguments:\n");
	for (int i = 1; i < argc; ++i) {
		fmt::print(stderr, "  - {}\n", argv[i]);
	}

	// set by the LLVM toolkit for the observed process
	if (auto const profile = env("LLVM_PROFILE_FILE")) {
		fmt::print(stderr, "LLVM_PROFILE_FILE: {}\n", *profile);
	}

	// `llvm-cov export ... <exe>` prints the coverage mapped from the exe;
	// the mock's executables hold the export they stand for
	using namespace std::literals;
	if (argc > 2 && argv[1] == "export"sv) {
		return mock::replay("llvm-cov"sv, cov::app::make_u8path(argv[argc - 1])) ? 0 : 1;
	}
}
