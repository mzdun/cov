// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <filesystem>
#include <string>
#include <string_view>
#include <toolkit.hh>
#include <vector>

// Support for Microsoft.CodeCoverage.Console, used by the MSVC toolkit
namespace cov::app::collect::ms_coverage {
	// name of the DLL used by the instrumented programs
	std::string runtime_name(std::string_view arch);

	// The tool puts each argument of the observed command inside quotes, but
	// does not escape anything already there.
	std::string escape_argument(std::string_view arg);

	// contents of the file for --settings
	std::string settings(config const& cfg);

	// Links the programs instrumented separately with the `collect`.
	std::string session_id();

	// Arguments of the tool instrumenting a single program.
	std::vector<std::string> instrument_arguments(std::filesystem::path const& settings,
	                                              std::string const& session,
	                                              std::filesystem::path const& program);

	// Checks the program itself, as `instrument` reports success, even if it
	// did nothing.
	bool instrumented(std::filesystem::path const& program);

	// All the arguments of the `collect`, up to and including the observed
	// command. The session may be empty. The output is in the `xml` format of the
	// tool, the only one with addresses of the functions.
	std::vector<std::string> arguments(std::filesystem::path const& settings,
	                                   std::string const& session,
	                                   std::filesystem::path const& output,
	                                   std::vector<std::filesystem::path> const& programs,
	                                   std::filesystem::path const& command,
	                                   args::arglist args);

	// Name of the file written by the `collect`, next to the final output.
	std::filesystem::path functions_path(std::filesystem::path const& output);

	// Arguments of the tool converting the results of the `collect` to Cobertura.
	std::vector<std::string> merge_arguments(std::filesystem::path const& functions,
	                                         std::filesystem::path const& output);

	// The tool sends usage data to Microsoft, unless told not to through the
	// environment. Must be called before starting it.
	void disable_telemetry();

	// The tool changes the programs in place and brings them back at the end,
	// unless it is killed; the ones instrumented separately are never brought
	// back. Cleans up after such run; returns false, if the program could not
	// be restored.
	bool restore(std::filesystem::path const& program);
}  // namespace cov::app::collect::ms_coverage
