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
#include <native/str.hh>
#include <occ_xml.hh>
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

	struct msvc_toolkit : toolkit {
		msvc_toolkit(std::filesystem::path const& compiler) : compiler_{compiler} {}

		bool load_config(config const& settings);
		bool get_version(config const& cfg);
		// a missing OpenCppCoverage is not an error: observe() runs the app without coverage
		// and report() only needs the XML it left behind
		void find_tools() {
			if (find_tool(occ_, occ_install_dir_, "OpenCppCoverage"sv, {})) occ_.make_preferred();
		}

		std::string_view label() const noexcept override { return "MSVC"sv; }
		std::string_view version() const noexcept override { return ver_; }

		void hello(config const&) const override {
			if (occ_.empty())
				fmt::print(stderr, "  [occ] <not found>\n");
			else
				fmt::print(stderr, "  [occ] {}\n", get_u8path(occ_));
			fmt::print(stderr, "  [filter] {}\n", occ_filter_);
			fmt::print(stderr, "  [outfile] {}\n", get_u8path("<bin>" / occ_dir_ / occ_output_));
		}

		void clean(config const& cfg) const override {
			std::error_code ignore{};
			std::filesystem::remove_all(cfg.bin_dir / occ_dir_ / occ_output_, ignore);
		}

		int observe(config const& cfg, std::string_view command, ::args::arglist args) const override {
			if (occ_.empty()) {
				fmt::print(stderr, "[msvc] OpenCppCoverage not found, running without coverage\n");
				return platform::call(make_u8path(command), args);
			}

			std::vector occ_args{
			    "-q"s,
			    "--working_dir"s,
			    dos_path(cfg.src_dir),  // GCOV_EXCL_LINE
			    "--export_type"s,
			    fmt::format("{}:{}", occ_filter_, dos_path(cfg.bin_dir / occ_dir_ / occ_output_)),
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

			std::filesystem::path cmd{};
			if (!find_tool(cmd, {}, command, {})) {
				cmd = make_u8path(command);  // GCOV_EXCL_LINE -- in testing env the observable just is
			}
			cmd.make_preferred();
			occ_args.push_back(get_u8path(cmd));
			for (auto index = 0u; index < args.size(); ++index) {
				auto arg = args[index];
				occ_args.push_back({arg.data(), arg.size()});
			}

			return platform::call(occ_, arguments{occ_args});
		}

		int report(config const&, coverage&) override;

	private:
		std::string ver_;
		std::filesystem::path compiler_;
		std::filesystem::path occ_;
		std::filesystem::path occ_install_dir_{};
		std::filesystem::path occ_dir_{"OpenCppCoverage"sv};
		std::string occ_filter_{"cobertura"sv};
		std::filesystem::path occ_output_{"cobertura.xml"sv};
	};

	std::unique_ptr<toolkit> msvc(config const& cfg) {
		auto tk = std::make_unique<msvc_toolkit>(cfg.compiler);
		if (!tk->load_config(cfg) || !tk->get_version(cfg)) {
			fmt::print(stderr, "[msvc] cannot configure the toolkit\n");
			tk.reset();
			return tk;
		}
		tk->find_tools();
		return tk;
	}

	bool msvc_toolkit::load_config(config const& settings) {
		auto cfg = git::config::create();
		cfg.add_file_ondisk(settings.cfg_dir / ".covcollect"sv);
		cfg.foreach_entry([this](git_config_entry const* entry) -> int {
			auto name = std::string_view{entry->name};
			static constexpr auto prefix = "msvc."sv;
#ifdef _WIN32
			auto const ext = ".exe"s;
#endif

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
			}
			return 0;
		});

		if (occ_install_dir_.empty()) occ_install_dir_ = default_occ_install_dir();
		// relative paths start at the directory with .covcollect
		occ_install_dir_ = (settings.cfg_dir / occ_install_dir_).lexically_normal();
		if (occ_dir_.empty()) occ_dir_ = "OpenCppCoverage"sv;
		if (occ_filter_.empty()) occ_filter_ = "cobertura"sv;
		if (occ_output_.empty()) occ_output_ = "cobertura.xml"sv;

		return true;
	}

	bool msvc_toolkit::get_version(config const& cfg) {
		static constexpr auto MSC_VER = "_MSC_VER\n_MSC_FULL_VER"sv;
		std::error_code ec{};
		auto const msc_ver = cfg.bin_dir / occ_dir_ / "msc_ver.c";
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
		auto const report_path = cfg.bin_dir / occ_dir_ / occ_output_;
		return occ_load(report_path, cfg, cvg) ? 0 : 1;
	}
}  // namespace cov::app::collect
