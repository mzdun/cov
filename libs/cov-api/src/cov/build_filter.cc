// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/build_filter.hh>
#include <string>
#include <utility>
#include <vector>

namespace cov {
	build_filter::build_filter(std::span<std::string const> props, repeated policy) : policy_{policy} {
		// One by one, or the last value would replace all the others
		for (auto const& prop : props) {
			for (auto& [name, value] : report::build::properties(report::builder::properties({&prop, 1})))
				expected_[name].push_back(std::move(value));
		}
	}

	bool build_filter::matches(report::build const& build) const {
		auto const props = report::build::properties(build.props_json());
		return std::ranges::all_of(expected_, [&props, policy = policy_](auto const& expected) {
			auto const it = props.find(expected.first);
			if (it == props.end()) return false;
			auto const same = [&actual = it->second](auto const& value) { return value == actual; };
			return policy == repeated::any ? std::ranges::any_of(expected.second, same)
			                               : std::ranges::all_of(expected.second, same);
		});
	}

	ref_ptr<report> build_filter::select(ref_ptr<report> const& from,
	                                     repository const& repo,
	                                     std::error_code& ec) const {
		std::vector<report::builder::info> selected{};
		for (auto const& entry : from->entries()) {
			if (!matches(*entry)) continue;

			auto const* hits = entry->hits();
			selected.push_back({
			    .build_id = entry->build_id(),
			    .hits = hits ? *hits : git::oid{},
			    .props = entry->props_json(),
			    .stats = entry->stats(),
			});

			if (auto const* files_id = entry->files_id()) {
				selected.back().files_id = *files_id;
				continue;
			}

			// Some of the old reports know only the builds
			auto const build = repo.lookup<cov::build>(entry->build_id(), ec);
			if (ec) return {};
			if (auto const* files_id = build->files_id()) selected.back().files_id = *files_id;
		}

		if (selected.empty()) return {};
		if (selected.size() == from->entries().size()) return from;

		auto stats = selected.front().stats;
		if (selected.size() > 1) {
			// The builds share the files, so their stats cannot be just added
			std::vector<ref_ptr<files>> lists{};
			lists.reserve(selected.size());
			for (auto const& build : selected) {
				lists.push_back(repo.lookup<files>(build.files_id, ec));
				if (ec) return {};
			}
			auto const merged = files::merge(lists, repo, ec);
			if (ec) return {};

			stats = io::v1::coverage_stats::init();
			for (auto const& file : merged->entries())
				stats += file->stats();
		}

		report::builder builds{};
		for (auto const& build : selected)
			builds.add_nfo(build);

		auto const* parent = from->parent_id();
		auto const parent_id = parent ? *parent : git::oid{};
		if (auto const* git_id = from->git_id()) {
			return report::create(from->oid(),
			                      {
			                          .parent_id = parent_id,
			                          .git_id = *git_id,
			                          .add_time_utc = from->add_time_utc(),
			                          .update_time_utc = from->update_time_utc(),
			                          .stats = stats,
			                      },
			                      builds.release());
		}

		// In the old reports, the commit is a part of the report
		auto const commit = from->git(repo, ec);
		if (ec) return {};
		return report::create(from->oid(), parent_id, commit, from->add_time_utc(), stats, builds.release());
	}
}  // namespace cov
