// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <cstdlib>
#include <optional>
#include <string>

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
	           "Inside observable (CTest stand-in)\n"
	           "arguments:\n");
	for (int i = 1; i < argc; ++i) {
		fmt::print(stderr, "  - {}\n", argv[i]);
	}

	// set by the LLVM toolkit for the observed process
	if (auto const profile = env("LLVM_PROFILE_FILE")) {
		fmt::print(stderr, "LLVM_PROFILE_FILE: {}\n", *profile);
	}
}
