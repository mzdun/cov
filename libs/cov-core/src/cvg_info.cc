// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <algorithm>
#include <cov/core/cvg_info.hh>
#include <cov/core/line_printer.hh>
#include <limits>
#include <string>
#include <vector>

using namespace std::literals;

namespace cov::core {
	using namespace lighter;

	inline size_t length_of(highlighted_line const& items) {
		if (items.empty()) return 0u;
		return items.back().furthest_end();
	}

	constexpr auto new_line = "new"sv;
	constexpr auto change_arrow = " -> "sv;

	size_t column_width(auto num) {
		if (!num) return 1;
		size_t result = 0;
		while (num) {
			++result;
			num /= 10;
		}
		return result;
	}

	cvg_info cvg_info::from_coverage(std::span<io::v1::coverage const> const& lines) {
		cvg_info result{};
		{
			unsigned line = 0;
			for (auto&& cvg : lines) {
				if (cvg.is_null) {
					line += cvg.value;
					continue;
				}
				line++;
				result.coverage[line] = cvg.value;
			}
		}

		return result;
	}

	void cvg_info::add_functions(cov::function_coverage const& input) { functions = input.merge_aliases(); }

	void cvg_info::find_chunks() {
		chunks.clear();
		auto fn = funcs();

		auto const mark_line = [&chunks = this->chunks](unsigned line) {
			auto const start = line <= 3 ? 1u : line - 3;
			auto const stop = line + 3;
			if (chunks.empty() || chunks.back().second + 3 < start) {
				chunks.push_back({start, stop});
			} else {
				chunks.back().second = stop;
			}
		};

		auto const mark_functions = [&mark_line](auto const& function) {
			if (!function.count) {
				mark_line(function.pos.start.line);
			}
		};

		for (auto [line, count] : coverage) {
			fn.before(line, mark_functions);
			fn.at(line, mark_functions);
			if (!count || changes.is_notable(line, count)) {
				mark_line(line);
			}
		}
		fn.rest(mark_functions);
	}

	void cvg_info::load_syntax(std::string_view text, std::string_view filename) {
		file_text = text;
		syntax = lighter::highlights::from(text, filename);
		if (!syntax.lines.empty() && syntax.lines.back().contents.empty()) {
			syntax.lines.pop_back();
		}

		if (chunks.empty()) chunks.push_back({1, static_cast<unsigned>(syntax.lines.size()) + 1});
	}

	std::optional<unsigned> cvg_info::max_count() const noexcept {
		std::optional<unsigned> result{};

		for (auto const& [start, stop] : chunks) {
			for (auto line_no = start; line_no <= stop; ++line_no) {
				auto it = coverage.find(line_no);
				if (it != coverage.end()) result = result ? std::max(*result, it->second) : it->second;
			}
		}

		for (auto const& fun : functions) {
			for (auto const& alias : soft_alias(fun)) {
				result = result ? std::max(*result, alias.count) : fun.count;
			}
		}

		return result;
	}

	view_columns cvg_info::column_widths() const noexcept {
		auto max = max_count();
		size_t change_width{};
		for (auto const& [start, stop] : chunks) {
			for (auto it = changes.lines.lower_bound(start); it != changes.lines.end() && it->first <= stop; ++it) {
				auto const& before = it->second.before;
				auto const width = before ? column_width(*before) + 1 : new_line.size();
				change_width = std::max(change_width, width + change_arrow.size());
			}
		}

		return {
		    .line_no_width = column_width(chunks.back().second),
		    .count_width = max ? column_width(*max) : 0,
		    .change_width = change_width,
		};
	}

	std::optional<unsigned> cvg_info::count_for(unsigned line_no) const noexcept {
		std::optional<unsigned> count = std::nullopt;
		auto it = coverage.find(line_no);
		if (it != coverage.end()) count = it->second;
		return count;
	}

	std::vector<aliased_name> cvg_info::soft_alias(cov::function_coverage::function const& fn) {
		std::vector<aliased_name> result{};
		for (auto const& name : fn.names) {
			std::string_view display = name.demangled;
			if (display.empty()) display = name.link;

			if (result.empty() || result.back().label != display) {
				result.push_back({display, name.count});
			} else {
				result.back().count += name.count;
			}
		}
		return result;
	}

	std::string cvg_info::to_string(aliased_name const& fn,
	                                view_columns const& widths,
	                                bool use_color,
	                                size_t max_width,
	                                unsigned total_count) const {
		if (max_width < std::numeric_limits<std::size_t>::max()) {
			static constexpr size_t MAGIC = 40;
			static constexpr size_t margins = 8;
			// GCOV_EXCL_START -- TODO: Add pty to test_driver
			max_width -= std::min(max_width, widths.count_width);
			max_width -= std::min(max_width, widths.line_no_width);
			max_width -= std::min(max_width, widths.change_width);
			max_width -= std::min(max_width, margins);
			max_width = std::max(max_width, MAGIC);
			// GCOV_EXCL_STOP
		}

		auto name = fn.label;
		std::string backing{};

		auto const shorten = name.size() > max_width;
		if (shorten) {
			// GCOV_EXCL_START -- TODO: Add pty to test_driver
			backing.assign(name.substr(0, max_width - 3));
			name = backing;
			// GCOV_EXCL_STOP
		}

		auto const count_column = fmt::format("{}x", fn.count);
		auto prefix = ""sv, suffix = ""sv;
		if (use_color) {
			prefix = "\033[2;49;39m"sv;
			suffix = "\033[m"sv;
		}

		return fmt::format(
		    // GCOV_EXCL_START[gcc]
		    "{} {:>{}} |{} {}", prefix, count_column,
		    widths.line_no_width + 3 + widths.change_width + widths.count_width + 1, suffix,
		    // GCOV_EXCL_STOP
		    line_printer::to_string(total_count, name, shorten, use_color));
	}

	std::string cvg_info::to_string(size_t line_no, view_columns const& widths, bool use_color) const {
		auto const count = count_for(static_cast<unsigned>(line_no));
		auto const& line = syntax.lines[line_no - 1];
		auto const length = length_of(line.contents);
		auto const line_text = file_text.substr(line.start, length);

		auto const count_column = count ? fmt::format("{}x", *count) : " "s;
		std::string change_column(widths.change_width, ' ');
		if (auto const it = changes.lines.find(static_cast<unsigned>(line_no)); it != changes.lines.end()) {
			auto const& before = it->second.before;
			auto const label = before ? fmt::format("{}x", *before) : std::string{new_line};
			change_column =
			    fmt::format("{}{:>{}}{}{}", use_color ? "\033[2;49;39m"sv : ""sv, label,
			                widths.change_width - change_arrow.size(), change_arrow, use_color ? "\033[m"sv : ""sv);
		}
		return fmt::format(
		    // GCOV_EXCL_START[gcc]
		    " {:>{}} | {}{:>{}} | {}", line_no, widths.line_no_width, change_column, count_column,
		    widths.count_width + 1,
		    line_printer::to_string(count, line_text, line.contents,
		                            // GCOV_EXCL_STOP
		                            syntax.dict, use_color));
	}
}  // namespace cov::core
