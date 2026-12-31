// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <cov/report.hh>
#include <cov/repository.hh>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace cov {
	struct report_build_impl : cov::report::build {
		report_build_impl(git::oid_view build_id,
		                  git::oid_view files_id,
		                  std::string_view props,
		                  io::v1::coverage_stats const& stats)
		    : build_id_{build_id.oid()}
		    , files_id_{files_id.oid()}
		    , props_{cov::report::builder::normalize(props)}
		    , stats_{stats} {}

		~report_build_impl() = default;

		git::oid const& build_id() const noexcept override { return build_id_; }
		git::oid const* files_id() const noexcept override { return files_id_.is_zero() ? nullptr : &files_id_; }
		std::string_view props_json() const noexcept override { return props_; }
		io::v1::coverage_stats const& stats() const noexcept override { return stats_; }

	private:
		git::oid build_id_{};
		git::oid files_id_{};
		std::string props_{};
		io::v1::coverage_stats stats_{};
	};

	struct report_impl : counted_impl<cov::report> {
		explicit report_impl(git::oid_view oid,
		                     git::oid_view parent,
		                     ref_ptr<commit_info> const& commit,
		                     sys_seconds add_time_utc,
		                     io::v1::coverage_stats const& stats,
		                     std::vector<std::unique_ptr<build>>&& builds)
		    : oid_{oid.oid()}
		    , parent_{parent.oid()}
		    , commit_{commit}
		    , add_time_utc_{add_time_utc}
		    , stats_{stats}
		    , builds_{std::move(builds)} {}

		git::oid const& oid() const noexcept override { return oid_; }
		git::oid const* parent_id() const noexcept override { return parent_.is_zero() ? nullptr : &parent_; }
		git::oid const* git_id() const noexcept override { return commit_ ? commit_->oid() : nullptr; }
		ref_ptr<commit_info> git(repository const&, std::error_code&) const override { return commit_; }
		ref_ptr<cov::files> files(repository const& repo, std::error_code& ec) const override {
			auto const* build = single_build();
			auto const* files_id = build ? build->files_id() : nullptr;
			return repo.lookup<cov::files>(files_id ? *files_id : git::oid{}, ec);
		}
		sys_seconds add_time_utc() const noexcept override { return add_time_utc_; }
		io::v1::coverage_stats const& stats() const noexcept override { return stats_; }
		std::span<std::unique_ptr<build> const> entries() const noexcept override { return builds_; }

	private:
		git::oid oid_{};
		git::oid parent_{};
		ref_ptr<commit_info> commit_{};
		sys_seconds add_time_utc_{};
		io::v1::coverage_stats stats_{};
		std::vector<std::unique_ptr<build>> builds_{};
	};
}  // namespace cov
