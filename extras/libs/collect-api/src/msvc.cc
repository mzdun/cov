// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <algorithm>
#include <cov/app/path.hh>
#include <cov/app/run.hh>
#include <cov/git2/config.hh>
#include <cov/io/file.hh>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <ms_coverage.hh>
#include <ms_functions.hh>
#include <native/str.hh>
#include <occ_xml.hh>
#include <set>
#include <string>
#include <string_view>
#include <system_error>
#include <task_watcher.hh>
#include <thread>
#include <thread_pool.hh>
#include <toolkit.hh>
#include <unordered_set>
#include <utility>
#include <vector>
#include <walk.hh>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <Windows.h>
// must come after Windows.h
#include <KnownFolders.h>
#include <ShlObj.h>
#endif

using namespace std::literals;

namespace cov::app::collect {
	namespace {
		std::filesystem::path program_files() {
#ifdef _WIN32
			PWSTR known{};
			auto const hr = SHGetKnownFolderPath(FOLDERID_ProgramFilesX64, KF_FLAG_DEFAULT, nullptr, &known);
			// needs to be freed, even if the call failed
			std::unique_ptr<wchar_t, decltype(&CoTaskMemFree)> const guard{known, CoTaskMemFree};
			if (SUCCEEDED(hr)) return known;
			// GCOV_EXCL_START -- 32-bit processes have no access to this folder
			[[unlikely]];
#endif
			return "C:/Program Files"sv;
			// GCOV_EXCL_STOP
		}
	}  // namespace

	// default location used by the 64-bit OpenCppCoverage installer
	std::filesystem::path default_occ_install_dir() { return program_files() / "OpenCppCoverage"sv; }

	std::string dos_path(std::filesystem::path path) {
		path.make_preferred();
		return get_u8path(path);
	}

	namespace {
		// an existing report with no files in it is a sign of wrong setup
		struct counting_coverage : coverage {
			explicit counting_coverage(coverage& next) : next_{next} {}
			std::unique_ptr<coverage_file> get_file_mt(std::string_view path) override {
				auto result = next_.get_file_mt(path);
				if (result) ++files;
				return result;
			}
			void handover_mt(std::unique_ptr<coverage_file>&& file) override { next_.handover_mt(std::move(file)); }

			size_t files{};

		private:
			coverage& next_;
		};
	}  // namespace

	struct msvc_toolkit : toolkit {
		msvc_toolkit(std::filesystem::path const& compiler) : compiler_{compiler} {}

		bool load_config(config const& settings);
		bool get_version(config const& cfg);
		// a missing OpenCppCoverage is not an error: observe() runs the app without coverage
		// and report() only needs the XML it left behind
		void find_tools() {
			// the default directory of the output depends on the tool, see output_path()
			std::error_code ec{};
			use_ms_coverage_ = !ms_coverage_.empty() && std::filesystem::is_regular_file(ms_coverage_, ec);
			if (find_tool(occ_, occ_install_dir_, "OpenCppCoverage"sv, {})) occ_.make_preferred();
		}

		std::string_view label() const noexcept override { return "MSVC"sv; }
		std::string_view version() const noexcept override { return ver_; }

		void hello(config const&) const override {
			if (use_ms_coverage_) {
				fmt::print(stderr, "  [coverage] {}\n", get_u8path(ms_coverage_));
				fmt::print(stderr, "  [outfile] {}\n", get_u8path("<bin>" / output_path()));
				return;
			}
			if (occ_.empty())
				fmt::print(stderr, "  [occ] <not found>\n");
			else
				fmt::print(stderr, "  [occ] {}\n", get_u8path(occ_));
			fmt::print(stderr, "  [filter] {}\n", occ_filter_);
			fmt::print(stderr, "  [outfile] {}\n", get_u8path("<bin>" / output_path()));
		}

		void clean(config const& cfg) const override {
			std::error_code ignore{};
			std::filesystem::remove_all(cfg.bin_dir / output_path(), ignore);
			if (!use_ms_coverage_) return;
			std::filesystem::remove_all(ms_coverage::functions_path(cfg.bin_dir / output_path()), ignore);
			restore(programs(cfg));
		}

		int observe(config const& cfg, std::string_view command, ::args::arglist args) const override {
			if (use_ms_coverage_) return observe_ms_coverage(cfg, command, args);
			if (!ms_coverage_.empty()) {
				fmt::print(stderr, "[msvc] {} not found, trying OpenCppCoverage\n", get_u8path(ms_coverage_));
			}

			if (occ_.empty()) {
				fmt::print(stderr, "[msvc] OpenCppCoverage not found, running without coverage\n");
				return platform::call(make_u8path(command), args);
			}

			std::vector occ_args{
			    "-q"s,
			    "--working_dir"s,
			    dos_path(cfg.src_dir),  // GCOV_EXCL_LINE
			    "--export_type"s,
			    fmt::format("{}:{}", occ_filter_, dos_path(cfg.bin_dir / output_path())),
			};
			// +2 for "--cover_children --"; +1 for the observed command
			occ_args.reserve(occ_args.size() + 2 * cfg.include.size() + 2 + 1 + args.size());

			for (auto const& include : cfg.include) {
				std::error_code ec{};
				auto src = std::filesystem::absolute(cfg.src_dir / include, ec);
				if (ec) continue;
				occ_args.push_back("--source"s);
				occ_args.push_back(dos_path(std::move(src)));
			}
			occ_args.push_back("--cover_children"s);
			occ_args.push_back("--"s);

			occ_args.push_back(get_u8path(find_command(command)));
			for (auto index = 0u; index < args.size(); ++index) {
				auto arg = args[index];
				occ_args.push_back({arg.data(), arg.size()});
			}

			return platform::call(occ_, arguments{occ_args});
		}

		int report(config const&, coverage&) override;

	private:
		static std::filesystem::path find_command(std::string_view command) {
			std::filesystem::path cmd{};
			if (!find_tool(cmd, {}, command, {})) {
				cmd = make_u8path(command);  // GCOV_EXCL_LINE -- in testing env the observable just is
			}
			cmd.make_preferred();
			return cmd;
		}

		static bool restore(std::vector<std::filesystem::path> const& programs) {
			auto result = true;
			for (auto const& program : programs) {
				if (ms_coverage::restore(program)) continue;
				// GCOV_EXCL_START
				[[unlikely]];
				fmt::print(stderr, "[msvc] cannot restore {}\n", get_u8path(program));
				result = false;
				// GCOV_EXCL_STOP
			}
			return result;
		}

		std::vector<std::filesystem::path> programs(config const& cfg) const {
			return find_executables(cfg.bin_dir, exec_, known_extensions_);
		}

		// `collect` instruments only .exe and .dll files and silently skips the others; the ones with
		// msvc.known-extension need a separate `instrument`. Returns the session linking them with
		// the `collect`, empty if there was no such program.
		std::string instrument_skipped(std::vector<std::filesystem::path> const& programs,
		                               std::filesystem::path const& settings) const {
			std::string session{};
			for (auto const& program : programs) {
				if (!known_extensions_.contains(normalized_extension(get_u8path(program.extension())))) continue;
				if (session.empty()) session = ms_coverage::session_id();
				auto tool_args = ms_coverage::instrument_arguments(settings, session, program);
				auto const result = platform::call(ms_coverage_, arguments{tool_args});
				if (result || !ms_coverage::instrumented(program)) {
					fmt::print(stderr, "[msvc] cannot instrument {}, is it linked with /PROFILE?\n",
					           get_u8path(program));
				}
			}
			return session;
		}

		std::filesystem::path output_dir() const {
			if (!occ_dir_.empty()) return occ_dir_;
			return use_ms_coverage_ ? "CodeCoverage"sv : "OpenCppCoverage"sv;
		}
		std::filesystem::path output_path() const { return output_dir() / occ_output_; }

		int observe_ms_coverage(config const& cfg, std::string_view command, ::args::arglist args) const;

		std::string ver_;
		std::filesystem::path compiler_;
		std::filesystem::path occ_;
		std::filesystem::path occ_install_dir_{};
		std::filesystem::path occ_dir_{};
		std::string occ_filter_{"cobertura"sv};
		std::filesystem::path occ_output_{"cobertura.xml"sv};
		std::filesystem::path ms_coverage_{};
		std::set<std::filesystem::path> exec_{};
		std::set<std::string> known_extensions_{};
		bool use_ms_coverage_{false};
	};

	std::unique_ptr<toolkit> msvc(config const& cfg) {
		auto tk = std::make_unique<msvc_toolkit>(cfg.compiler);
		// get_version uses the output directory, which depends on the tools
		if (!tk->load_config(cfg) || (tk->find_tools(), !tk->get_version(cfg))) {
			fmt::print(stderr, "[msvc] cannot configure the toolkit\n");
			tk.reset();
			return tk;
		}
		return tk;
	}

	bool msvc_toolkit::load_config(config const& settings) {
		auto cfg = git::config::create();
		cfg.add_file_ondisk(settings.cfg_dir / ".covcollect"sv);
		cfg.foreach_entry([this](git_config_entry const* entry) -> int {
			auto name = std::string_view{entry->name};
			static constexpr auto prefix = "msvc."sv;

			if (!name.starts_with(prefix)) return 0;
			auto key = name.substr(prefix.length());

			if (key == "occ-dir"sv) {
				occ_install_dir_ = make_u8path(entry->value);
			} else if (key == "output-dir"sv) {
				occ_dir_ = make_u8path(entry->value);
			} else if (key == "filter"sv) {
				occ_filter_ = entry->value;
			} else if (key == "output"sv) {
				occ_output_ = entry->value;
			} else if (key == "coverage-tool"sv) {
				ms_coverage_ = make_u8path(entry->value);
			} else if (key == "exec"sv) {
				exec_.insert(make_u8path(entry->value));
			} else if (key == "known-extension"sv) {
				auto ext = normalized_extension(entry->value);
				// always known and handled by `collect` itself
				if (ext != "."sv && ext != ".exe"sv && ext != ".dll"sv) known_extensions_.insert(std::move(ext));
			}
			return 0;
		});

		if (occ_install_dir_.empty()) occ_install_dir_ = default_occ_install_dir();
		// relative paths start at the directory with .covcollect
		occ_install_dir_ = (settings.cfg_dir / occ_install_dir_).lexically_normal();
		if (!ms_coverage_.empty()) ms_coverage_ = (settings.cfg_dir / ms_coverage_).lexically_normal();
		if (occ_filter_.empty()) occ_filter_ = "cobertura"sv;
		if (occ_output_.empty()) occ_output_ = "cobertura.xml"sv;

		return true;
	}

	bool msvc_toolkit::get_version(config const& cfg) {
		static constexpr auto MSC_VER = "_MSC_VER\n_MSC_FULL_VER"sv;
		std::error_code ec{};
		auto const msc_ver = cfg.bin_dir / output_dir() / "msc_ver.c";
		std::filesystem::create_directories(msc_ver.parent_path(), ec);
		if (ec) return false;
		{
			auto file = io::fopen(msc_ver, "w");
			if (!file) return false;
			if (file.store(MSC_VER.data(), MSC_VER.size()) != MSC_VER.size()) return false;
		}
		std::vector cl_args = {"/nologo"s, "/EP"s, get_u8path(msc_ver.filename())};
		auto proc = platform::run(cfg.compiler, arguments{cl_args}, msc_ver.parent_path(), {});
		if (proc.return_code) {
			std::fwrite(proc.error.data(), 1, proc.error.size(), stderr);
			return false;
		}

		auto const ver_text = trim({reinterpret_cast<char const*>(proc.output.data()), proc.output.size()});
		auto const ver_lines = split(ver_text, '\n');
		auto const first_line = trim(ver_lines.front());
		if (first_line.empty() ||
		    !std::all_of(first_line.begin(), first_line.end(), [](char c) { return c >= '0' && c <= '9'; })) {
			fmt::print(stderr, "[msvc] cannot read _MSC_VER from `{}`\n", get_u8path(cfg.compiler));
			return false;
		}

		auto major = first_line.substr(0, 2);
		auto minor = first_line.size() > 2 ? first_line.substr(2) : "00"sv;

		if (ver_lines.size() > 1) {
			auto const second_line = trim(ver_lines[1]);
			if (second_line.size() > first_line.size()) {
				auto const patch = second_line.substr(first_line.size());

				ver_ = fmt::format("{}.{}.{}", major, minor, patch);
				return true;
			}
		}
		// GCOV_EXCL_START -- true cl.exe supports both macros, mock will just write two lines
		[[unlikely]];
		ver_ = fmt::format("{}.{}", major, minor);
		return true;
		// GCOV_EXCL_STOP
	}

	int msvc_toolkit::report(config const& cfg, coverage& cvg) {
		auto const report_path = cfg.bin_dir / output_path();
		if (!use_ms_coverage_) return occ_load(report_path, cfg, cvg) ? 0 : 1;

		// the tool reports success, even if it did not instrument anything
		counting_coverage counter{cvg};
		// a report from an older version has only the Cobertura
		auto const has_functions =
		    ms_coverage::load_functions(ms_coverage::functions_path(report_path), programs(cfg), cvg);
		if (!occ_load(report_path, cfg, counter, !has_functions)) {
			fmt::print(stderr, "[msvc] cannot read {}\n", get_u8path(report_path));
			return 1;
		}
		if (!counter.files) {
			fmt::print(stderr,
			           "[msvc] no coverage in {}\n"
			           "[msvc] are the programs from msvc.exec linked with /PROFILE?\n",
			           get_u8path(report_path));
			return 1;
		}
		return 0;
	}

	int msvc_toolkit::observe_ms_coverage(config const& cfg, std::string_view command, ::args::arglist args) const {
		auto const programs = this->programs(cfg);
		if (programs.empty()) {
			fmt::print(stderr, "[msvc] nothing to observe, no program matches msvc.exec\n");
			return 1;
		}
		// instrumenting a program for the second time would lose the original
		if (!restore(programs)) return 1;

		std::error_code ignore{};
		auto const output = cfg.bin_dir / output_path();
		auto const functions = ms_coverage::functions_path(output);
		std::filesystem::remove_all(output, ignore);
		std::filesystem::remove_all(functions, ignore);

		auto const settings_path = cfg.bin_dir / output_dir() / "coverage.config"sv;
		{
			auto const settings = ms_coverage::settings(cfg);
			auto file = io::fopen(settings_path, "wb");
			if (!file || file.store(settings.data(), settings.size()) != settings.size()) {
				fmt::print(stderr, "[msvc] cannot write {}\n", get_u8path(settings_path));
				return 1;
			}
		}

		ms_coverage::disable_telemetry();
		auto const session = instrument_skipped(programs, settings_path);
		auto tool_args =
		    ms_coverage::arguments(settings_path, session, functions, programs, find_command(command), args);
		auto result = platform::call(ms_coverage_, arguments{tool_args}, cfg.src_dir, {});
		if (!restore(programs)) return 1;

		// the lines are taken from Cobertura; without the first file, the tool already told what is wrong
		if (std::filesystem::exists(functions, ignore)) {
			auto merge_args = ms_coverage::merge_arguments(functions, output);
			if (platform::call(ms_coverage_, arguments{merge_args})) {
				fmt::print(stderr, "[msvc] cannot convert {} to Cobertura\n", get_u8path(functions));
				if (!result) result = 1;
			}
		}
		return result;
	}
}  // namespace cov::app::collect
