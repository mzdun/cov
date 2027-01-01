// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/report_range.hh>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace cov {
	namespace {
		using namespace std::literals;

		ref_ptr<files> files_of(auto const& object, repository const& repo) {
			std::error_code ec{};
			auto result = object->files(repo, ec);
			if (ec) result.reset();
			return result;
		}

		std::vector<file_stats> without_changes(files const& list) {
			std::vector<file_stats> result{};  // GCOV_EXCL_LINE -- NRVO exception cleanup
			result.reserve(list.entries().size());
			for (auto const& entry : list.entries()) {
				auto const* functions_id = entry->recount_functions_id();
				auto const functions = functions_id ? *functions_id : git::oid{};
				result.push_back({
				    .filename = std::string{entry->path()},
				    .current = entry->stats(),
				    .previous = entry->stats(),
				    .diff_kind = file_diff::normal,
				    .current_functions = functions,
				    .previous_functions = functions,
				});
			}
			return result;
		}
	}  // namespace

	ref_ptr<files> files_from(git::oid_view id, repository const& repo) {
		std::error_code ec{};
		auto const generic = repo.lookup<object>(id, ec);
		if (!generic || ec) return {};

		if (auto const obj = as_a<report>(generic); obj) return files_of(obj, repo);
		if (auto const obj = as_a<build>(generic); obj) return files_of(obj, repo);
		return as_a<files>(generic);
	}

	void report_range::select(build_filter const& filter, repository const& repo, std::error_code& ec) {
		newer.reset();
		older.reset();

		auto const current = repo.lookup<report>(range.to, ec);
		if (ec) return;
		auto selected = filter.select(current, repo, ec);
		if (ec || !selected) return;

		if (auto const id = older_id(repo); id) {
			auto const previous = repo.lookup<report>(*id, ec);
			if (ec) return;
			older = filter.select(previous, repo, ec);
			if (ec) return;
		}
		newer = std::move(selected);
	}

	std::string report_range::list_builds(repository const& repo) const {
		std::string result{};
		std::error_code ec{};
		auto const current = repo.lookup<report>(range.to, ec);
		if (!current || ec) return result;

		auto const env = placeholder::environment::from(repo, use_feature::no, use_feature::yes);
		auto const format = formatter::from("%n  %mZ"sv);
		for (auto const& entry : current->entries()) {
			auto const facade = placeholder::object_facade::present_build(entry.get(), &repo);
			result.append(format.format(facade.get(), env));
		}
		return result;
	}

	std::vector<file_stats> report_range::diff(repository const& repo, std::error_code& ec) const {
		if (newer) return repo.diff_betwen_reports(newer, older ? older : newer, ec);

		if (range.single && !revs::is_report(repo, range.to)) {
			if (auto const list = files_from(range.to, repo); list) return without_changes(*list);
		}

		auto const current = repo.lookup<report>(range.to, ec);
		if (ec) return {};
		if (range.single) return repo.diff_with_parent(current, ec);

		auto const previous = repo.lookup<report>(range.from, ec);
		if (ec) return {};
		return repo.diff_betwen_reports(current, previous, ec);
	}

	ref_ptr<files> report_range::newer_files(repository const& repo) const {
		return newer ? files_of(newer, repo) : files_from(range.to, repo);
	}

	ref_ptr<files> report_range::older_files(repository const& repo) const {
		if (newer) return older ? files_of(older, repo) : ref_ptr<files>{};
		auto const id = older_id(repo);
		return id ? files_from(*id, repo) : ref_ptr<files>{};
	}

	std::unique_ptr<placeholder::object_facade> report_range::present_newer(repository const& repo) const {
		return newer ? placeholder::object_facade::present_report(newer, &repo)
		             : placeholder::object_facade::present_oid(range.to, repo);
	}

	std::optional<git::oid> report_range::older_id(repository const& repo) const {
		if (!range.single) {
			if (range.from == range.to) return std::nullopt;
			return range.from;
		}

		std::error_code ec{};
		auto const current = repo.lookup<report>(range.to, ec);
		if (!current || ec || !current->parent_id()) return std::nullopt;
		return *current->parent_id();
	}
}  // namespace cov
