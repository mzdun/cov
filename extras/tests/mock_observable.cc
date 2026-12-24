// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>

int main(int argc, char* argv[]) {
	fmt::print(stderr,
	           "Inside observable (CTest stand-in)\n"
	           "arguments:\n");
	for (int i = 1; i < argc; ++i) {
		fmt::print(stderr, "  - {}\n", argv[i]);
	}
}
