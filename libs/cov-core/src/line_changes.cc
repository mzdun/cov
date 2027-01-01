// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/diff.h>
#include <cov/core/line_changes.hh>
#include <utility>
#include <vector>

namespace cov::core {
	namespace {
		struct hunk {
			unsigned old_start, old_lines;
			unsigned new_start, new_lines;
		};

		std::vector<hunk> diff(std::string_view older, std::string_view newer) {
			std::vector<hunk> result{};
			if (older == newer) return result;

			git_diff_options opts = GIT_DIFF_OPTIONS_INIT;
			opts.context_lines = 0;
			opts.interhunk_lines = 0;
			opts.flags = GIT_DIFF_FORCE_TEXT;

			auto const on_hunk = [](git_diff_delta const*, git_diff_hunk const* data, void* payload) {
				static_cast<std::vector<hunk>*>(payload)->push_back({
				    .old_start = static_cast<unsigned>(data->old_start),
				    .old_lines = static_cast<unsigned>(data->old_lines),
				    .new_start = static_cast<unsigned>(data->new_start),
				    .new_lines = static_cast<unsigned>(data->new_lines),
				});
				return 0;
			};
			git_diff_buffers(older.data(), older.size(), nullptr, newer.data(), newer.size(), nullptr, &opts, nullptr,
			                 nullptr, on_hunk, nullptr, &result);
			return result;
		}

		// Needs to be asked about the lines in ascending order
		class line_matcher {
		public:
			explicit line_matcher(std::vector<hunk> hunks) : hunks_{std::move(hunks)} {}

			std::optional<unsigned> older(unsigned line_no) {
				// Without any new lines, the hunk starts at the line before it
				while (next_ < hunks_.size()) {
					auto const& hunk = hunks_[next_];
					auto const start = hunk.new_lines ? hunk.new_start : hunk.new_start + 1;
					if (line_no < start) break;
					if (line_no < start + hunk.new_lines) return std::nullopt;
					removed_ += hunk.old_lines;
					added_ += hunk.new_lines;
					++next_;
				}
				return line_no - added_ + removed_;
			}

		private:
			std::vector<hunk> hunks_;
			size_t next_{};
			unsigned added_{};
			unsigned removed_{};
		};
	}  // namespace

	line_changes line_changes::between(coverage_map const& older,
	                                   std::string_view older_text,
	                                   coverage_map const& newer,
	                                   std::string_view newer_text) {
		line_changes result{};
		line_matcher matcher{diff(older_text, newer_text)};

		for (auto const& [line_no, count] : newer) {
			auto const older_line = matcher.older(line_no);
			if (!older_line) {
				result.lines[line_no] = {};
				if (!count) ++result.new_uncovered;
				continue;
			}

			auto const it = older.find(*older_line);
			if (it == older.end() || !it->second == !count) continue;
			result.lines[line_no] = {.before = it->second};
			++(count ? result.gained : result.lost);
		}

		return result;
	}
}  // namespace cov::core
