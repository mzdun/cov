// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#define NOMINMAX

#include <fmt/format.h>
#include <args/actions.hpp>
#include <cov/app/path.hh>
#include <cov/app/show.hh>
#include <cov/core/c++filt.hh>
#include <cov/core/cvg_info.hh>
#include <cov/core/line_printer.hh>
#include <cov/format.hh>
#include <cov/git2/blob.hh>
#include <cov/git2/repository.hh>
#include <cov/module.hh>
#include <cstdio>
#include <hilite/hilite.hh>
#include <hilite/lighter.hh>
#include <hilite/none.hh>
#include <limits>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <unordered_set>
#include <utility>
#include <vector>

#ifdef _WIN32
#include <Windows.h>
#include <io.h>
#else
#include <errno.h>
#include <sys/ioctl.h>
#include <unistd.h>
#define _isatty(FD) isatty(FD)
#define _fileno(OBJ) fileno(OBJ)
#endif

namespace cov::app::builtin::show {
	namespace {
		// GCOV_EXCL_START -- TODO: Add pty to test_driver
		size_t terminal_width(FILE* out) noexcept {
#ifdef _WIN32
			CONSOLE_SCREEN_BUFFER_INFO buffer = {};
			auto handle = reinterpret_cast<HANDLE>(_get_osfhandle(_fileno(out)));
			if (handle == INVALID_HANDLE_VALUE || !GetConsoleScreenBufferInfo(handle, &buffer)) return 0;
			return buffer.dwSize.X < 0 ? 0u : static_cast<size_t>(buffer.dwSize.X);
#else
			winsize w;
			while (ioctl(fileno(out), TIOCGWINSZ, &w) == -1) {
				if (errno != EINTR) return 0;
			}
			return w.ws_col;
#endif
		}
		// GCOV_EXCL_STOP
	}  // namespace

	std::vector<file_stats> report_diff(app::show::parser::response const& info, std::error_code& ec) {
		if (info.newer) return info.repo.diff_betwen_reports(info.newer, info.older ? info.older : info.newer, ec);

		if (info.range.single) {
			std::error_code ec1{}, ec2{};
			auto const build = info.repo.lookup<cov::build>(info.range.to, ec1);
			auto files = info.repo.lookup<cov::files>(info.range.to, ec2);
			if (!ec1 && build) {
				ec2.clear();
				files = build->files(info.repo, ec2);
			}
			if (!ec2 && files) {
				std::vector<file_stats> result{};  // GCOV_EXCL_LINE -- NRVO exception cleanup
				result.reserve(files->entries().size());
				for (auto const& entry : files->entries()) {
					auto const path_view = entry->path();
					auto path = std::string{path_view.data(), path_view.size()};
					auto const* functions_id = entry->recount_functions_id();
					auto const functions = functions_id ? *functions_id : git::oid{};
					result.push_back({
					    .filename = std::move(path),
					    .current = entry->stats(),
					    .previous = entry->stats(),
					    .diff_kind = file_diff::normal,
					    .current_functions = functions,
					    .previous_functions = functions,
					});
				}
				return result;
			}
		}

		auto const newer = info.repo.lookup<cov::report>(info.range.to, ec);
		if (ec) return {};

		if (info.range.single) {
			return info.repo.diff_with_parent(newer, ec);
		}

		auto const older = info.repo.lookup<cov::report>(info.range.from, ec);
		if (ec) return {};

		return info.repo.diff_betwen_reports(newer, older, ec);
	}

	ref_ptr<cov::files> get_files(git::oid_view id, cov::repository const& repo) {
		std::error_code ec{};
		auto generic = repo.lookup<cov::object>(id, ec);
		if (!generic || ec) return {};

		if (auto report = as_a<cov::report>(generic); report) {
			auto files = report->files(repo, ec);
			if (ec) files.reset();
			return files;
		}

		if (auto build = as_a<cov::build>(generic); build) {
			auto files = build->files(repo, ec);
			if (ec) files.reset();
			return files;
		}

		if (auto files = as_a<cov::files>(generic); files) {
			return files;
		}

		// The only objects coming here are those above...
		[[unlikely]];  // GCOV_EXCL_LINE
		return {};     // GCOV_EXCL_LINE
	}

	std::string percentage(projection::coverage_stats const& stats) {
		if (!stats.lines.relevant) return "100.00%"s;
		auto const ratio = stats.lines.calc(2);
		return fmt::format("{}.{:02}%", ratio.whole, ratio.fraction);
	}

	ref_ptr<cov::files> newer_files(app::show::parser::response const& info) {
		if (!info.newer) return get_files(info.range.to, info.repo);

		std::error_code ec{};
		auto files = info.newer->files(info.repo, ec);
		if (ec) files.reset();
		return files;
	}

	std::unique_ptr<placeholder::object_facade> present_newer(app::show::parser::response const& info) {
		return info.newer ? placeholder::object_facade::present_report(info.newer, &info.repo)
		                  : placeholder::object_facade::present_oid(info.range.to, info.repo);
	}

	// A single report is a range starting at its parent, the same as in report_diff
	std::optional<git::oid> older_end(app::show::parser::response const& info) {
		if (!info.range.single) {
			if (info.range.from == info.range.to) return std::nullopt;
			return info.range.from;
		}

		std::error_code ec{};
		auto const newer = info.repo.lookup<cov::report>(info.range.to, ec);
		if (!newer || ec || !newer->parent_id()) return std::nullopt;
		return *newer->parent_id();
	}

	ref_ptr<cov::files> older_files(app::show::parser::response const& info) {
		if (info.newer) {
			std::error_code ec{};
			auto files = info.older ? info.older->files(info.repo, ec) : ref_ptr<cov::files>{};
			if (ec) files.reset();
			return files;
		}

		auto const older_id = older_end(info);
		return older_id ? get_files(*older_id, info.repo) : ref_ptr<cov::files>{};
	}

	// What was the coverage of the lines at the older end of the range
	std::optional<core::line_changes> compare_lines(app::show::parser::response const& info,
	                                                projection::entry const& entry,
	                                                core::cvg_info const& cvg,
	                                                std::string_view text) {
		auto const files = older_files(info);
		if (!files) return std::nullopt;

		auto const* older = files->by_path(entry.previous_name.empty() ? entry.name.expanded : entry.previous_name);
		if (!older) return std::nullopt;

		std::error_code ec{};
		auto const lines = older->load_lines(info.repo, ec);
		if (!lines || ec) return std::nullopt;
		auto const data = older->get_contents(info.repo, ec);
		if (ec) return std::nullopt;

		return core::line_changes::between(core::cvg_info::from_coverage(lines->coverage()).coverage,
		                                   {reinterpret_cast<char const*>(data.data()), data.size()}, cvg.coverage,
		                                   text);
	}

	int handle(std::string_view tool, args::arglist args) {
		using namespace str;
		using placeholder::color;

		app::show::parser p{{tool, args}, {platform::locale_dir(), ::lngs::system_locales()}};
		auto info = p.parse();
		std::error_code ec{};

		auto mods = cov::modules::from_report(info.range.to, info.repo, ec);
		if (ec) {
			if (ec == git::errc::notfound) {
				ec = {};
			} else if (ec == cov::errc::wrong_object_type) {
				ec.clear();
				mods = cov::modules::make_modules("/"s, {});
			} else {                  // GCOV_EXCL_LINE
				p.error(ec, p.tr());  // GCOV_EXCL_LINE
			}
		}

		auto view = projection::report_filter{mods.get(), p.module.value_or(std::string{}), info.path};
		auto entries = view.project(report_diff(info, ec), &info.repo);
		if (ec) p.error(ec, p.tr());

		app::show::environment env{.colorizer = p.colorizer(),
		                           .marks = placeholder::environment::rating_from(info.repo)};

		auto const is_standalone =
		    entries.size() == 1 && entries.front().type == projection::entry_type::standalone_file;

		auto const is_root = !is_standalone && view.module.filter.empty() && view.fname.prefix.empty();

		auto const print_build_props = [&info, &p = p]() {
			using namespace std::chrono;
			auto const now = floor<seconds>(system_clock::now());

			auto const facade = present_newer(info);
			if (!facade) return;
#define BUILDS "%{?prop[%C(yellow)build%Creset %mZ%n%]}"
			auto const format = facade->name() == "report"sv ? ("%{B[" BUILDS "%]}"sv) : BUILDS ""sv;
			auto const build_format = formatter::from(format);
			fmt::print("{}", build_format.format(facade.get(), {.now = now,
			                                                    .hash_length = 9,
			                                                    .names = {},
			                                                    .colorize = p.colorizer(),
			                                                    .decorate = true,
			                                                    .prop_names = false}));
		};

		auto const print_module = [&] {
			if (view.module.filter.empty()) return;
			fmt::print("{}module {}{}\n", env.color_for(color::yellow), view.module.filter,
			           env.color_for(color::reset));
		};

		// The header is always about the newer end of the range
		auto const print_header_as_stored = [&](placeholder::object_facade* facade, git::oid const* id) {
			return p.show.selected_format == known_format::raw && facade && id &&
			       p.show.print_stored(info.repo, *facade, *id);
		};

		auto new_line = true;
		if (is_root) {
			if (!info.range.single && info.range.from == info.range.to) {
				info.range.single = true;
				info.range.from = {};
			}

			auto const facade = present_newer(info);
			if (print_header_as_stored(facade.get(), &info.range.to)) {
				fmt::print("\n");
			} else if (info.newer && facade) {
				p.show.print(info.repo, *facade);
			} else {
				p.show.print(info.repo, info.range, 1);
			}
			new_line = false;
		} else if (is_standalone) {
			print_module();
			fmt::print("{}file {}{}\n", env.color_for(color::yellow), entries.front().name.expanded,
			           env.color_for(color::reset));

			auto files = newer_files(info);
			if (files) {
				auto const entry = files->by_path(entries.front().name.expanded);
				if (entry) {
					auto const facade = placeholder::object_facade::present_file(entry, &info.repo);
					if (!print_header_as_stored(facade.get(), entry->coverage_id())) {
						p.show.selected_format = known_format::raw;
						p.show.print(info.repo, *facade, true);
					}
				}
			}

			print_build_props();
		} else {
			print_module();
			if (!view.fname.prefix.empty()) {
				fmt::print("{}directory {}{}\n", env.color_for(color::yellow), view.fname.prefix,
				           env.color_for(color::reset));
			}

			print_build_props();
		}

		if (!is_standalone) {
			if (new_line) fmt::print("\n");
			env.print_table(entries);
			return 0;
		}

		auto const files = newer_files(info);
		if (!files) return 1;

		auto const* file_entry = files->by_path(entries.front().name.expanded);
		if (!file_entry) return 1;
		auto const coverage = file_entry->coverage(info.repo, ec);
		if (!coverage || ec || !coverage->contents_id()) return 1;

		auto const replacements = core::load_replacements(platform::sys_root(), info.repo);

		core::cvg_info cvg{};
		bool with_functions{true};

		auto const display_width =
		    cov::platform::is_terminal(stdout) ? terminal_width(stdout) : std::numeric_limits<size_t>::max();

		if (auto const lines = file_entry->load_lines(info.repo, ec); lines && !ec) {
			cvg = core::cvg_info::from_coverage(lines->coverage());
		}

		if (with_functions) {
			auto const functions = file_entry->load_functions(info.repo, ec);
			if (functions && !ec) cvg.add_functions(*functions);
		}

		auto const data = file_entry->get_contents(info.repo, ec);
		if (ec) p.error(ec, p.tr());
		auto const text = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};

		if (auto changes = compare_lines(info, entries.front(), cvg, text); changes) {
			auto const& stats = entries.front().stats;
			auto const before = percentage(stats.previous);
			auto const after = percentage(stats.current);
			if (before != after || changes->gained || changes->lost || changes->new_uncovered) {
				fmt::print("{}change{} {} -> {}", env.color_for(color::yellow), env.color_for(color::reset), before,
				           after);
				if (changes->gained) fmt::print(", gained {}", changes->gained);
				if (changes->lost) fmt::print(", lost {}", changes->lost);
				if (changes->new_uncovered) fmt::print(", new uncovered {}", changes->new_uncovered);
				fmt::print("\n");
			}
			cvg.changes = std::move(*changes);
		}

		// Without any chunks, load_syntax selects the entire file
		if (!info.names_object) {
			cvg.find_chunks();
			if (cvg.chunks.empty()) return 0;
		}
		cvg.load_syntax(text, entries.front().name.display);

		auto clr = p.show.color_type;
		if (clr == use_feature::automatic) {
			clr = cov::platform::is_terminal(stdout) ? use_feature::yes : use_feature::no;
		}

		auto const widths = cvg.column_widths();
		auto fn = cvg.funcs();

		bool first = true;
		for (auto const& [start, stop] : cvg.chunks) {
			if (first)
				first = false;
			else
				fmt::print("\n");
			fmt::print("\n");

			bool ran_out_of_lines{false};
			for (auto line_no = start; line_no <= stop; ++line_no) {
				if (!cvg.has_line(line_no)) {
					ran_out_of_lines = true;
					break;
				}
				fn.at(line_no, [=, &widths](auto const& function) {
					auto const aliases = core::cvg_info::soft_alias(function);
					for (auto const& alias : aliases) {
						auto const renamed =
						    cxx_filt::Parser::statement_from(alias.label).simplified(replacements, 0).str();
						fmt::print("{}\n",
						           cvg.to_string(core::aliased_name{.label = renamed, .count = alias.count}, widths,
						                         clr == use_feature::yes, display_width, function.count));
					}
				});

				fmt::print("{}\n", cvg.to_string(line_no, widths, clr == use_feature::yes));
			}
			if (ran_out_of_lines) break;
		}

		fmt::print("\n");
		return 0;
	}
}  // namespace cov::app::builtin::show
