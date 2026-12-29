// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string_view>

namespace {
	// the path is relative to nothing, tests always use absolute ones
	std::filesystem::path output_path(int argc, char* argv[]) {
		for (int i = 2; i < argc - 1; ++i) {
			if (argv[i] == std::string_view{"--output"}) return argv[i + 1];
		}
		return {};
	}
}  // namespace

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

	if (argc > 2 && argv[1] == std::string_view{"instrument"}) {
		// like the real one, reports success, even if there was nothing to do
		std::filesystem::path const program{argv[argc - 1]};
		if (program.stem() == "no-profile") return 0;
		auto original = program;
		original += ".orig";
		std::filesystem::copy_file(program, original);
		std::ofstream{program, std::ios::binary | std::ios::app} << "static_covrun64.dll";
		return 0;
	}

	auto const output = output_path(argc, argv);
	if (argc > 2 && argv[1] == std::string_view{"merge"}) {
		if (output.stem() == "no-merge") return 3;
		std::ofstream{output, std::ios::binary} << "<coverage/>";
		return 0;
	}

	if (output.stem() != "no-output.functions") std::ofstream{output, std::ios::binary} << "<results/>";
	return 7;
}
