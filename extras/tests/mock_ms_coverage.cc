// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <cstdlib>

int main(int argc, char* argv[]) {
	auto const opt_out = std::getenv("DOTNET_COVERAGE_TELEMETRY_OPTOUT");
	fmt::print(stderr,
	           "Inside Microsoft.CodeCoverage.Console mock\n"
	           "telemetry opt-out: {}\n"
	           "arguments:\n",
	           opt_out ? opt_out : "<not set>");
	for (int i = 1; i < argc; ++i) {
		fmt::print(stderr, "  - {}\n", argv[i]);
	}
	return 7;
}
