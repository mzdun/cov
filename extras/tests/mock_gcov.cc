// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <string_view>
#include "mock_replay.hh"

using namespace std::literals;

int main(int argc, char* argv[]) {
	fmt::print(stderr,
	           "Inside gcov mock\n"
	           "arguments:\n");
	for (int i = 1; i < argc; ++i) {
		fmt::print(stderr, "  - {}\n", argv[i]);
	}

	// `gcov --json-format --stdout` prints one JSON document per notes file;
	// the mock's notes files are the documents it prints
	int ret = 0;
	for (int i = 1; i < argc; ++i) {
		std::string_view const arg{argv[i]};
		if (!arg.ends_with(".gcno"sv)) continue;
		if (!mock::replay("gcov"sv, cov::app::make_u8path(arg))) ret = 1;
	}
	return ret;
}
