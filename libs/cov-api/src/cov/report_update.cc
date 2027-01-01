// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/git2/commit.hh>
#include <cov/report_update.hh>
#include <string>
#include <utility>
#include <vector>

namespace cov {
	namespace {
		std::error_code cannot_write() { return std::make_error_code(std::errc::io_error); }  // GCOV_EXCL_LINE

		// Writes everything there is to know about the file in the new format
		bool rewrite_file(files::entry const& entry,
		                  repository& repo,
		                  files::builder& visits,
		                  files::builder& hits,
		                  io::v1::coverage_stats& total,
		                  std::error_code& ec) {
			auto const coverage = entry.coverage(repo, ec);
			if (ec) return false;
			auto const lines = entry.load_lines(repo, ec);
			if (ec) return false;
			auto const functions = entry.load_functions(repo, ec);
			if (ec) return false;

			auto stats = entry.stats();
			git::oid lines_id{}, lines_hits{}, functions_id{}, functions_hits{};
			if (lines) {
				// some of the old stats are one line short
				stats.lines_total = std::max(stats.lines_total, lines->line_count());
				if (!repo.write(lines_id, lines) || !repo.calc_id(lines_hits, lines->hits())) return false;
			}
			if (functions && !functions->entries().empty()) {
				// some of the old stats count names and not positions
				stats.functions = functions->stats();
				if (!repo.write(functions_id, functions) || !repo.calc_id(functions_hits, functions->hits()))
					return false;  // GCOV_EXCL_LINE
			}

			auto const* contents_id = coverage->contents_id();
			auto const contents = contents_id ? *contents_id : git::oid{};
			git::oid coverage_id{}, coverage_hits{};
			if (!repo.write(coverage_id, file_coverage::create(stats, contents, lines_id, functions_id, git::oid{})) ||
			    !repo.calc_id(coverage_hits,
			                  file_coverage::create(stats, contents, lines_hits, functions_hits, git::oid{})))
				return false;  // GCOV_EXCL_LINE

			visits.add(entry.path(), stats, coverage_id);
			hits.add(entry.path(), stats, coverage_hits);
			total += stats;
			return true;
		}
	}  // namespace

	git::oid report_update::git_id(std::error_code& ec) {
		if (!git_id_.is_zero()) return git_id_;
		if (auto const* id = current_->git_id()) return git_id_ = *id;

		auto info = current_->git(*repo_, ec);
		if (ec) return {};

		// An old report does not have everything, so look for the commit first
		std::error_code ignore{};
		auto const commit = git::commit::lookup(repo_->git(), info->commit_id(), ignore);
		if (!ignore && commit) info = commit_info::from(commit, info->branch());
		if (!repo_->write(git_id_, info)) ec = cannot_write();
		return git_id_;
	}

	void report_update::keep(report::build const& build, std::error_code& ec) {
		auto info = build.files_id() && build.hits() ? report::builder::info{.build_id = build.build_id(),
		                                                                     .files_id = *build.files_id(),
		                                                                     .hits = *build.hits(),
		                                                                     .props = build.props_json(),
		                                                                     .stats = build.stats()}
		                                             : rewrite(build, ec);
		if (!ec) builds_.push_back(info);
	}

	void report_update::add(report::builder::info const& build) { builds_.push_back(build); }

	report::builder::info report_update::rewrite(report::build const& entry, std::error_code& ec) {
		auto const commit = git_id(ec);
		if (ec) return {};
		auto const build = repo_->lookup<cov::build>(entry.build_id(), ec);
		if (ec) return {};
		auto const files = build->files(*repo_, ec);
		if (ec) return {};

		report::builder::info result{.props = entry.props_json()};
		files::builder visits{}, hits{};
		for (auto const& file : files->entries()) {
			if (!rewrite_file(*file, *repo_, visits, hits, result.stats, ec)) {
				if (!ec) ec = cannot_write();  // GCOV_EXCL_LINE
				return {};                     // GCOV_EXCL_LINE
			}
		}

		if (!repo_->write(result.files_id, visits.extract(git::oid{})) ||
		    !repo_->calc_id(result.hits, hits.extract(git::oid{})) ||
		    !repo_->write(result.build_id, cov::build::create({.git_id = commit,
		                                                       .files_id = result.files_id,
		                                                       .hits = result.hits,
		                                                       .collect_time_utc = build->collect_time_utc(),
		                                                       .props_json = result.props,
		                                                       .stats = result.stats})))
			ec = cannot_write();  // GCOV_EXCL_LINE
		return result;
	}

	git::oid report_update::write(sys_seconds update_time_utc, std::error_code& ec, std::string* mismatched) {
		auto const commit = git_id(ec);
		if (ec) return {};

		std::vector<ref_ptr<files>> lists{};
		lists.reserve(builds_.size());
		report::builder builder{};
		for (auto const& build : builds_) {
			lists.push_back(repo_->lookup<files>(build.files_id, ec));
			if (ec) return {};
			builder.add_nfo(build);
		}

		auto const merged = files::merge(lists, *repo_, ec, mismatched);
		if (ec) return {};

		io::v1::coverage_stats stats{};
		for (auto const& file : merged->entries())
			stats += file->stats();
		file_count_ = merged->entries().size();

		auto const* parent = current_->parent_id();
		git::oid result{};
		if (!repo_->write(result, report::create(
		                              {
		                                  .parent_id = parent ? *parent : git::oid{},
		                                  .git_id = commit,
		                                  .add_time_utc = current_->add_time_utc(),
		                                  .update_time_utc = update_time_utc,
		                                  .stats = stats,
		                              },
		                              builder.release())))
			ec = cannot_write();  // GCOV_EXCL_LINE
		return result;
	}
}  // namespace cov
