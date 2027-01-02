// Copyright (c) 2024 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/core/c++filt.hh>
#include <cov/core/report_stats.hh>
#include <cov/format.hh>
#include <cov/io/file.hh>
#include <cov/module.hh>
#include <cstdio>
#include <native/path.hh>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include <web/link_service.hh>
#include "json_report.hh"
#include "parser.hh"
#include "stage.hh"

using namespace std::literals;

namespace cov::app::report_export {
	struct counted_actions {
		size_t count;
		size_t index{1};
		size_t prev_line_length{0};

		// GCOV_EXCL_START
		[[noreturn]] void error(parser& p, std::error_code const& ec) {
			if (cov::platform::is_terminal(stdout)) fmt::print("\n");
			p.error(ec, p.tr());
		}
		// GCOV_EXCL_STOP

		void on_action(std::string_view action) {
			if (cov::platform::is_terminal(stdout)) {
				// GCOV_EXCL_START -- this needs pseudo-TTY in json-runner
				fmt::print("\r\033[2K[{}/{}] {}", index, count, action);
				std::fflush(stdout);
				// GCOV_EXCL_STOP
			} else {  // GCOV_EXCL_LINE[MSVC]
				fmt::print("[{}/{}] {}\n", index, count, action);
			}
			++index;
		}
		~counted_actions() {
			if (cov::platform::is_terminal(stdout)) fmt::print("\n");
		}
	};

	void html_report(web::stage stage, parser& p, int debug_level) {
		std::error_code ec{};

		stage.initialize(ec);
		if (ec) p.error(ec, p.tr());

		auto const pages = stage.list_pages_in_report();
		counted_actions logger{.count = pages.size()};

		for (auto const& item : pages) {
			logger.on_action(get_generic_u8path(item.filename));
			auto state = stage.next_page(item, ec);
			if (ec) logger.error(p, ec);

			auto ctx = state.create_context(stage, ec, debug_level);
			if (ec) logger.error(p, ec);

			auto page_text = stage.tmplt.render(state.template_name, ctx);

			auto out = io::fopen(state.full_path, "wb");
			if (!out) {
				// GCOV_EXCL_START
				auto const error = errno;
				ec = std::make_error_code(error ? static_cast<std::errc>(error) : std::errc::permission_denied);
				logger.error(p, ec);
				// GCOV_EXCL_STOP
			}

			out.store(page_text.c_str(), page_text.size());
		}
	}

	void export_json(report_range const& range,
	                 std::filesystem::path const& filename,
	                 cov::repository const& repo,
	                 parser& p) {
		std::error_code ec{};

		json_report report{filename, repo};
		report.initialize(range, ec);
		if (ec == cov::errc::wrong_object_type)
			p.error("--json needs either a report or a build, which knows its commit");
		if (ec) p.error(ec, p.tr());

		if (auto const dirname = filename.parent_path(); !dirname.empty()) {
			std::filesystem::create_directories(dirname, ec);
			if (ec) p.error(ec, p.tr());
		}

		counted_actions logger{.count = report.size()};
		for (size_t position = 0; position < report.size(); ++position) {
			logger.on_action(get_generic_u8path(report.filename(position)));
			report.write(position, ec);
			if (ec) logger.error(p, ec);
		}
	}

	int handle(args::args_view const& args) {
		parser p{args, {platform::core_extensions::locale_dir(), ::lngs::system_locales()}};
		auto info = p.parse();

		if (info.only_json) {
			export_json(info, make_u8path(info.path), info.repo, p);
			return 0;
		}

		std::error_code ec{};
		auto mods = cov::modules::from_report(info.range.to, info.repo, ec);
		if (ec) {
			if (ec == git::errc::notfound) {
				ec = {};  // GCOV_EXCL_LINE
			} else if (ec == cov::errc::wrong_object_type) {
				ec.clear();
				mods = cov::modules::make_modules("/"s, {});
			} else {                  // GCOV_EXCL_LINE
				p.error(ec, p.tr());  // GCOV_EXCL_LINE
			}
		}

		auto diff = info.diff(info.repo, ec);
		if (ec) p.error(ec, p.tr());

		struct mod {
			std::vector<std::string> prefixes, files;
		};

		for (auto const& item : diff) {
			size_t length{};
			std::string module_name{};
			for (auto const& entry : mods->entries()) {
				for (std::string_view prefix : entry.prefixes) {
					if (!prefix.empty() && prefix.back() == '/') prefix = prefix.substr(0, prefix.length() - 1);
					if (item.filename.starts_with(prefix) &&
					    (item.filename.length() == prefix.length() || item.filename[prefix.length()] == '/') &&
					    length < prefix.length()) {
						length = prefix.length();
						module_name = entry.name;
					}
				}
			}
		}

		auto const system = platform::core_extensions::sys_root();

		html_report({.marks = placeholder::environment::rating_from(info.repo),
		             .mods = std::move(mods),
		             .diff = std::move(diff),
		             .out_dir = info.path,
		             .repo = info.repo,
		             .range = info,
		             .replacements = core::load_replacements(system, info.repo, info.verbose > 0)},
		            p, info.verbose);

		return 0;
	}
}  // namespace cov::app::report_export

int tool(args::args_view const& args) { return cov::app::report_export::handle(args); }
