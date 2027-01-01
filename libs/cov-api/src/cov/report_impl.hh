// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <cov/report.hh>
#include <cov/repository.hh>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace cov {
	struct report_build_impl : cov::report::build {
		explicit report_build_impl(cov::report::builder::info const& nfo)
		    : build_id_{nfo.build_id}
		    , files_id_{nfo.files_id}
		    , hits_{nfo.hits}
		    , props_{cov::report::builder::normalize(nfo.props)}
		    , stats_{nfo.stats} {}

		~report_build_impl() = default;

		git::oid const& build_id() const noexcept override { return build_id_; }
		git::oid const* files_id() const noexcept override { return files_id_.is_zero() ? nullptr : &files_id_; }
		git::oid const* hits() const noexcept override { return hits_.is_zero() ? nullptr : &hits_; }
		std::string_view props_json() const noexcept override { return props_; }
		io::v1::coverage_stats const& stats() const noexcept override { return stats_; }

	private:
		git::oid build_id_{};
		git::oid files_id_{};
		git::oid hits_{};
		std::string props_{};
		io::v1::coverage_stats stats_{};
	};

	struct report_impl : counted_impl<cov::report> {
		// The commit is null, if it needs to be looked up
		explicit report_impl(git::oid_view oid,
		                     cov::report::info const& nfo,
		                     ref_ptr<commit_info> const& commit,
		                     std::vector<std::unique_ptr<build>>&& builds)
		    : oid_{oid.oid()}, info_{nfo}, commit_{commit}, builds_{std::move(builds)} {}

		git::oid const& oid() const noexcept override { return oid_; }
		git::oid const* parent_id() const noexcept override { return non_zero(info_.parent_id); }
		git::oid const* git_id() const noexcept override { return non_zero(info_.git_id); }
		ref_ptr<commit_info> git(repository const& repo, std::error_code& ec) const override {
			if (commit_ || !git_id()) return commit_;
			return repo.lookup<commit_info>(*git_id(), ec);
		}
		ref_ptr<cov::files> files(repository const& repo, std::error_code& ec) const override {
			if (builds_.size() > 1) return merged_files(repo, ec);
			auto const* build = single_build();
			auto const* files_id = build ? build->files_id() : nullptr;
			return repo.lookup<cov::files>(files_id ? *files_id : git::oid{}, ec);
		}
		sys_seconds add_time_utc() const noexcept override { return info_.add_time_utc; }
		std::optional<sys_seconds> update_time_utc() const noexcept override { return info_.update_time_utc; }
		io::v1::coverage_stats const& stats() const noexcept override { return info_.stats; }
		std::span<std::unique_ptr<build> const> entries() const noexcept override { return builds_; }

	private:
		static git::oid const* non_zero(git::oid const& id) noexcept { return id.is_zero() ? nullptr : &id; }

		ref_ptr<cov::files> merged_files(repository const& repo, std::error_code& ec) const {
			std::vector<ref_ptr<cov::files>> lists{};
			lists.reserve(builds_.size());
			for (auto const& build : builds_) {
				auto const* files_id = build->files_id();
				lists.push_back(repo.lookup<cov::files>(files_id ? *files_id : git::oid{}, ec));
				if (ec) return {};
			}
			return cov::files::merge(lists, repo, ec);
		}

		git::oid oid_{};
		cov::report::info info_{};
		ref_ptr<commit_info> commit_{};
		std::vector<std::unique_ptr<build>> builds_{};
	};
}  // namespace cov
