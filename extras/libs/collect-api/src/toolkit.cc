// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include "toolkit.hh"

#include <fmt/format.h>
#include <array>
#include <cctype>
#include <cov/app/path.hh>
#include <cov/app/run.hh>
#include <cov/git2/config.hh>
#include <cov/io/file.hh>
#include <cstdio>
#include <filesystem>
#include <memory>
#include <native/str.hh>
#include <set>
#include <string>
#include <system_error>
#include <utility>
#include <vector>
#include <walk.hh>

using namespace std::literals;

namespace cov::app::collect {
	std::unique_ptr<toolkit> llvm(config const& cfg, std::span<std::string_view const> lines);
	std::unique_ptr<toolkit> gnu(config const& cfg, std::span<std::string_view const> lines);
	std::unique_ptr<toolkit> msvc(config const& cfg);

	static constexpr std::array toolkits = {gnu, llvm};

	coverage_file::~coverage_file() = default;
	coverage::~coverage() = default;
	toolkit::~toolkit() = default;

	bool toolkit::needs_preprocess() const { return false; }
	// GCOV_EXCL_START
	// classes overriding needs_preprocess() override also this, classes leaving
	// needs_preprocess() as is will not have this method called
	int toolkit::preprocess(config const&) { return 0; }
	// GCOV_EXCL_STOP

	bool toolkit::find_tool(std::filesystem::path& dst,
	                        std::filesystem::path const& hint,
	                        std::string_view tool,
	                        std::span<std::string_view const> version) {
		std::vector<std::string> names{};
		names.reserve(version.size() + 1);
		while (!version.empty()) {
			names.push_back(fmt::format("{}-{}", tool, fmt::join(version, ".")));
			version = version.subspan(0, version.size() - 1);
		}
		names.push_back(fmt::format("{}", tool));
		auto result = platform::find_program(names, hint);
		if (!result) return false;
		dst = std::move(*result);
		return true;
	}

	void toolkit::remove_all(std::filesystem::path const& mask) {
		walk(mask, [&](std::filesystem::path const& path) {
			std::error_code ignore{};
			// fmt::print(stderr, "{}\n", get_u8path(path));
			std::filesystem::remove(path, ignore);
		});
	}

	std::string toolkit::normalized_extension(std::string_view ext) {
		std::string result{};
		result.reserve(ext.size() + 1);
		if (!ext.starts_with('.')) result.push_back('.');
		for (auto c : ext)
			result.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
		return result;
	}

	std::vector<std::filesystem::path> toolkit::find_executables(
	    std::filesystem::path const& bin_dir,
	    std::set<std::filesystem::path> const& patterns,
	    [[maybe_unused]] std::set<std::string> const& known_extensions) {
		std::set<std::filesystem::path> execs{};

		for (auto pattern : patterns) {
#ifdef _WIN32
			auto const ext = normalized_extension(get_u8path(pattern.extension()));
			if (ext != ".exe"sv && ext != ".dll"sv && !known_extensions.contains(ext)) pattern += ".exe"sv;
#endif
			auto const path = std::filesystem::weakly_canonical(bin_dir / pattern);
			walk(path, [&execs](auto const& found) {
				auto f = io::fopen(found, "rb");
				if (f) {
					char hash_bang[2];
					if (f.load(hash_bang, 2) == 2) {
						if (hash_bang[0] == '#' && hash_bang[1] == '!') {
							// it's a script!
							return;
						}
					}
				}
				execs.insert(found);
			});
		}

		return {execs.begin(), execs.end()};
	}

	std::unique_ptr<toolkit> recognize_toolkit(config const& cfg) {
		if (cfg.compiler.filename() == L"cl.exe"sv) return msvc(cfg);
		char ver[] = "--version";
		char* v_args[] = {ver, nullptr};
		auto const proc = platform::run(cfg.compiler, {1, v_args});
		if (proc.return_code) return {};

		auto view = trim({reinterpret_cast<char const*>(proc.output.data()), proc.output.size()});
		auto lines = split(view, '\n');

		for (auto toolkit : toolkits) {
			auto result = toolkit(cfg, lines);
			if (result) return result;
		}

		fmt::print(stderr,
		           "[toolkit] could not find toolkit compatible with the compiler;\n"
		           "[toolkit]   called: `{} --version`\n",
		           get_u8path(cfg.compiler));
		if (!lines.empty() && !lines.front().empty())
			fmt::print(stderr, "[toolkit]   first line: `{}`\n", lines.front());

		return {};
	}

	void config::load(std::filesystem::path const& filename) {
		cfg_dir = std::filesystem::weakly_canonical(filename.parent_path());
		compiler.clear();
		bin_dir.clear();
		src_dir.clear();
		include.clear();
		exclude.clear();
		output.clear();

		auto cfg = git::config::create();
		cfg.add_file_ondisk(filename);
		cfg.foreach_entry([this](git_config_entry const* entry) -> int {
			auto view = std::string_view{entry->name};
			if (view.starts_with("collect."sv)) {
				auto key = view.substr("collect."sv.length());

				if (key == "compiler"sv) {
					this->compiler = make_u8path(entry->value);
					return 0;
				}

				if (key == "output"sv) {
					this->output = make_u8path(entry->value);
					return 0;
				}

				if (key == "bin-dir"sv) {
					this->bin_dir = std::filesystem::weakly_canonical(this->cfg_dir / make_u8path(entry->value));
					return 0;
				}

				if (key == "src-dir"sv) {
					this->src_dir = std::filesystem::weakly_canonical(this->cfg_dir / make_u8path(entry->value));
					return 0;
				}

				if (key == "include"sv) {
					this->include.push_back(make_u8path(entry->value));
					return 0;
				}

				if (key == "exclude"sv) {
					this->exclude.push_back(make_u8path(entry->value));
					return 0;
				}
			}

			return 0;
		});

		if (src_dir.empty()) src_dir = cfg_dir;
		if (bin_dir.empty()) bin_dir = src_dir;
		if (output.empty()) output = "cov-collect.json";
	}
}  // namespace cov::app::collect
