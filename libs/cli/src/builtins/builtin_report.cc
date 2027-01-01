// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/chrono.h>
#include <fmt/format.h>
#include <cov/app/args.hh>
#include <cov/app/cov_report_tr.hh>
#include <cov/app/errors_tr.hh>
#include <cov/app/path.hh>
#include <cov/app/report.hh>
#include <cov/app/report_command.hh>
#include <cov/app/rt_path.hh>
#include <cov/io/file.hh>

namespace cov::app::builtin::report {
	using namespace app::report;
	using namespace std::filesystem;
	using namespace std::literals;

	int handle(std::string_view tool, args::arglist args) {
		using namespace str;
		parser p{{tool, args}, {platform::locale_dir(), ::lngs::system_locales()}};
		auto [repo, report, props] = p.parse();
		if (p.removes_builds()) return p.remove_from_current_report(repo);

		std::error_code ec{};
		auto const commit = git_commit::load(repo.git(), report.git.head, ec);
		if (ec) {
			p.data_error(replng::ERROR_CANNOT_LOAD_COMMIT);
		}
		auto files = stored_file::from(commit, report.files, p);

		auto it = files.begin();
		for (auto const& file : report.files) {
			auto& compiled = *it++;
			compiled.store(repo, file, p);
		}

		cov::report::builder::info build{.props = props};
		for (auto const& file : files) {
			build.stats += file.stats;
		}

		auto const now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
		git::oid git_id{};
		if (!repo.write(git_id, cov::commit_info::from(commit.commit, report.git.branch)) ||
		    !stored_file::store_tree(build.files_id, build.hits, repo, report.files, files) ||
		    !p.store_build(repo, git_id, now, build)) {
			// GCOV_EXCL_START
			[[unlikely]];
			p.data_error(replng::ERROR_CANNOT_WRITE_TO_DB);
		}  // GCOV_EXCL_STOP

		auto const [branch, current_id, same_report, file_count] =
		    p.adds_build() ? p.add_to_current_report(repo, git_id, now, build)
		                   : p.update_current_branch(repo, git_id, now, build);

		if (same_report) {
			fmt::print("{}\n", p.tr()(replng::WARNING_NO_CHANGES_IN_REPORT));
			return 0;
		}

		auto const resulting = repo.lookup<cov::report>(current_id, ec);
		if (!resulting || ec) {
			// GCOV_EXCL_START
			[[unlikely]];
			p.data_error(replng::ERROR_CANNOT_READ_FROM_DB);
		}  // GCOV_EXCL_STOP

		p.print_report(branch, p.adds_build() ? file_count : files.size(), resulting, repo);

		return 0;
	}
}  // namespace cov::app::builtin::report
