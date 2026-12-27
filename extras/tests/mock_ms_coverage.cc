// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>

int main(int argc, char* argv[]) {
	fmt::print(stderr,
	           "Inside Microsoft.CodeCoverage.Console mock\n"
	           "arguments:\n");
	for (int i = 1; i < argc; ++i) {
		fmt::print(stderr, "  - {}\n", argv[i]);
	}
	return 7;
}
