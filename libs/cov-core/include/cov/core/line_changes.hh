// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <map>
#include <optional>
#include <string_view>

namespace cov::core {
	// A line of the newer file, which is either new or was covered and is not
	// anymore (or the other way round). Changes of the count alone are not here
	struct line_change {
		std::optional<unsigned> before{};  // empty for new lines

		bool operator==(line_change const&) const noexcept = default;
	};

	// All the line numbers here are counted from 1
	struct line_changes {
		using coverage_map = std::map<unsigned, unsigned>;

		std::map<unsigned, line_change> lines{};
		unsigned gained{};
		unsigned lost{};
		unsigned new_uncovered{};

		// Lines are matched by their text, so code moved by an edit above it is
		// not a change
		static line_changes between(coverage_map const& older,
		                            std::string_view older_text,
		                            coverage_map const& newer,
		                            std::string_view newer_text);

		// New and covered lines are marked, but are not worth showing on their own
		bool is_notable(unsigned line_no, unsigned count) const noexcept {
			auto const it = lines.find(line_no);
			return it != lines.end() && (it->second.before || !count);
		}
	};
}  // namespace cov::core
