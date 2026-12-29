// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "ms_coverage.hh"

#include <fmt/format.h>
#include <stdlib.h>
#include <algorithm>
#include <cov/app/path.hh>
#include <cov/io/file.hh>
#include <cstddef>
#include <cstdio>
#include <filesystem>
#include <iterator>
#include <random>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

using namespace std::literals;

namespace cov::app::collect::ms_coverage {
	namespace {
		static constexpr std::string_view architectures[] = {"64"sv, "32"sv, "arm64"sv};

		std::string regex_escape(std::string_view text) {
			std::string result{};
			result.reserve(text.size() * 2);
			for (auto c : text) {
				if (R"(\^$.|?*+()[]{}# )"sv.find(c) != std::string_view::npos) result.push_back('\\');
				result.push_back(c);
			}
			return result;
		}

		std::string xml_escape(std::string_view text) {
			std::string result{};
			result.reserve(text.size());
			for (auto c : text) {
				switch (c) {
					case '&':
						result.append("&amp;"sv);
						break;
					case '<':
						result.append("&lt;"sv);
						break;
					case '>':
						result.append("&gt;"sv);
						break;
					default:
						result.push_back(c);
						break;
				}
			}
			return result;
		}

		std::filesystem::path with_suffix(std::filesystem::path path, std::string_view suffix) {
			path += suffix;
			return path;
		}
	}  // namespace

	// The entire name must not be a literal: with it, this very program would
	// look like an instrumented one.
	std::string runtime_name(std::string_view arch) { return fmt::format("static_covrun{}.dll", arch); }

	bool instrumented(std::filesystem::path const& program) {
		auto const data = io::fopen(program, "rb").read();
		auto const view = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};
		return std::any_of(std::begin(architectures), std::end(architectures),
		                   [view](auto arch) { return view.find(runtime_name(arch)) != std::string_view::npos; });
	}

	std::string session_id() {
		std::random_device rd{};
		return fmt::format("cov-{:08x}{:08x}", rd(), rd());
	}

	std::vector<std::string> instrument_arguments(std::filesystem::path const& settings,
	                                              std::string const& session,
	                                              std::filesystem::path const& program) {
		return {
		    "instrument"s,   "--nologo"s, "--settings"s,       get_u8path(settings),
		    "--session-id"s, session,     get_u8path(program),
		};
	}

	std::string escape_argument(std::string_view arg) {
		std::string result{};
		result.reserve(arg.size());
		size_t backslashes = 0;
		for (auto c : arg) {
			if (c == '\\') {
				++backslashes;
			} else {
				if (c == '"') result.append(backslashes + 1, '\\');
				backslashes = 0;
			}
			result.push_back(c);
		}
		// these would escape the closing quote
		result.append(backslashes, '\\');
		return result;
	}

	std::string settings(config const& cfg) {
		std::string sources{};
		for (auto const& include : cfg.include) {
			auto const path = get_u8path((cfg.src_dir / include).lexically_normal());
			sources.append(fmt::format("        <Source>^{}([\\\\/].*)?$</Source>\n", xml_escape(regex_escape(path))));
		}
		if (!sources.empty()) sources = fmt::format("      <Include>\n{}      </Include>\n", sources);

		return fmt::format(
		    "<?xml version=\"1.0\" encoding=\"utf-8\"?>\n"
		    "<Configuration>\n"
		    "  <CodeCoverage>\n"
		    "    <EnableStaticNativeInstrumentation>True</EnableStaticNativeInstrumentation>\n"
		    "    <EnableDynamicNativeInstrumentation>False</EnableDynamicNativeInstrumentation>\n"
		    "    <EnableStaticManagedInstrumentation>False</EnableStaticManagedInstrumentation>\n"
		    "    <EnableDynamicManagedInstrumentation>False</EnableDynamicManagedInstrumentation>\n"
		    "    <CollectFromChildProcesses>True</CollectFromChildProcesses>\n"
		    "    <Sources>\n"
		    "{}"
		    "    </Sources>\n"
		    "  </CodeCoverage>\n"
		    "</Configuration>\n",
		    sources);
	}

	std::vector<std::string> arguments(std::filesystem::path const& settings,
	                                   std::string const& session,
	                                   std::filesystem::path const& output,
	                                   std::vector<std::filesystem::path> const& programs,
	                                   std::filesystem::path const& command,
	                                   args::arglist args) {
		std::vector result{
		    "collect"s,         "--nologo"s, "--settings"s, get_u8path(settings),
		    "--output-format"s, "xml"s,      "--output"s,   get_u8path(output),
		};
		// +2 for the session, +2 for "--" and the observed command
		result.reserve(result.size() + 2 + 2 * programs.size() + 2 + args.size());

		if (!session.empty()) {
			result.push_back("--session-id"s);
			result.push_back(session);
		}

		// anything missing here, also when already instrumented, is left out of the report
		for (auto const& program : programs) {
			result.push_back("--include-files"s);
			result.push_back(get_u8path(program));
		}

		// without it, the tool takes the options it knows from the command
		result.push_back("--"s);
		result.push_back(get_u8path(command));
		for (auto index = 0u; index < args.size(); ++index) {
			auto const arg = args[index];
			result.push_back(escape_argument({arg.data(), arg.size()}));
		}
		return result;
	}

	std::filesystem::path functions_path(std::filesystem::path const& output) {
		auto result = output;
		return result.replace_extension(".functions.xml"sv);
	}

	std::vector<std::string> merge_arguments(std::filesystem::path const& functions,
	                                         std::filesystem::path const& output) {
		return {
		    "merge"s,     "--nologo"s, "--disable-console-output"s, "--output-format"s,
		    "cobertura"s, "--output"s, get_u8path(output),          get_u8path(functions),
		};
	}

	void disable_telemetry() {
		static constexpr auto name = "DOTNET_COVERAGE_TELEMETRY_OPTOUT";
#ifdef _WIN32
		_putenv_s(name, "1");
#else
		setenv(name, "1", 1);
#endif
	}

	bool restore(std::filesystem::path const& program) {
		std::error_code ec{};
		auto const original = with_suffix(program, ".orig"sv);
		auto pdb = program;
		pdb.replace_extension(".instr.pdb"sv);

		auto const has_original = std::filesystem::exists(original, ec);
		// the tool may be killed after it created only some of the files
		if (!has_original && !std::filesystem::exists(pdb, ec)) return true;

		if (has_original) {
			// a program built after the tool was killed is newer than the original
			if (instrumented(program)) {
				std::filesystem::rename(original, program, ec);
				if (ec) return false;
			} else {
				std::filesystem::remove(original, ec);
			}
		}

		std::filesystem::remove(pdb, ec);
		for (auto arch : architectures) {
			std::filesystem::remove(program.parent_path() / runtime_name(arch), ec);
		}
		return true;
	}
}  // namespace cov::app::collect::ms_coverage
