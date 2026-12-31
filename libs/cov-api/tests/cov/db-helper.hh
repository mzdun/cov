// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/db.hh>
#include <cov/io/types.hh>
#include <cov/report.hh>
#include <filesystem>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace cov::testing {
	using line_cvg = std::map<unsigned, unsigned>;

	struct file {
		std::string_view name;
		line_cvg lines{};
		unsigned finish{};

		// Database is anything with write(id, object)
		template <typename Database>
		bool add_to(files::builder& builder,
		            Database& db,
		            io::v1::coverage_stats const& stats,
		            git::oid_view lines_id,
		            git::oid_view functions_id,
		            git::oid_view branch_id) const {
			git::oid coverage_id{};
			if (!db.write(coverage_id, file_coverage::create(stats, contents_id(), lines_id, functions_id, branch_id)))
				return false;
			builder.add(name, stats, coverage_id);
			return true;
		}

		// There is no such blob, but the id cannot be missing
		static git::oid contents_id() { return git::oid::from("92b91e27801bbd1ee4e2cc456b81be767a03fbbf"); }
	};

	struct git_commit {
		git::oid commit{};
		std::string branch{};
		std::string author_name{};
		std::string author_email{};
		std::string committer_name{};
		std::string committer_email{};
		std::string message{};
		sys_seconds commit_time_utc{};

		ref_ptr<commit_info> info() const {
			return commit_info::create(
			    commit, branch, {.name = author_name, .email = author_email, .date = commit_time_utc},
			    {.name = committer_name, .email = committer_email, .date = commit_time_utc}, {}, message);
		}
	};

	struct report {
		git::oid parent{};
		sys_seconds add_time_utc{};
		git_commit head{};
		std::vector<file> files{};
	};

	inline ref_ptr<line_coverage> from_lines(line_cvg const& lines, unsigned finish = 0) {
		size_t need = lines.size();
		unsigned prev_line = 0;
		for (auto&& [line, count] : lines) {
			auto const nulls = line - prev_line - 1;
			if (nulls) need += 1;
			prev_line = line;
		}

		std::vector<io::v1::coverage> result{};
		result.reserve(need);

#ifdef __GNUC__
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wconversion"
#endif
		prev_line = 0;
		for (auto&& [line, count] : lines) {
			auto const nulls = line - prev_line - 1;
			if (nulls) result.push_back({.value = nulls, .is_null = 1});
			result.push_back({.value = count, .is_null = 0});
			prev_line = line;
		}
#ifdef __GNUC__
#pragma GCC diagnostic pop
#endif

		return line_coverage::create(prev_line + finish, std::move(result));
	}

	inline line_cvg from_coverage(line_coverage const& lines, unsigned& finish) {
		line_cvg result{};
		unsigned line = 0;
		for (auto&& cvg : lines.coverage()) {
			if (cvg.is_null) {
				line += cvg.value;
				continue;
			}
			line++;
			result[line] = cvg.value;
		}

		finish = lines.line_count() - line;

		return result;
	}

	inline io::v1::coverage_stats stats(line_coverage const& lines) {
		auto result = io::v1::coverage_stats::init();
		for (auto&& cvg : lines.coverage()) {
			result += cvg;
		}
		result.lines_total = lines.line_count();
		return result;
	}
}  // namespace cov::testing
