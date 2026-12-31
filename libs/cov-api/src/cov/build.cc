// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/report.hh>
#include <cov/repository.hh>
#include <string>

namespace cov {
	namespace {
		struct impl : counted_impl<cov::build> {
			explicit impl(git::oid_view oid,
			              git::oid_view file_list,
			              sys_seconds collect_time_utc,
			              std::string_view props_json,
			              io::v1::coverage_stats const& stats)
			    : oid_{oid.oid()}
			    , file_list_{file_list.oid()}
			    , collect_time_utc_{collect_time_utc}
			    , props_json_{cov::report::builder::normalize(props_json)}
			    , stats_{stats} {}

			git::oid const& oid() const noexcept override { return oid_; }
			// v1 build does not know anything about the commit
			git::oid const* git_id() const noexcept override { return nullptr; }
			ref_ptr<commit_info> git(repository const&, std::error_code&) const override { return {}; }
			git::oid const* files_id() const noexcept override { return file_list_.is_zero() ? nullptr : &file_list_; }
			ref_ptr<cov::files> files(repository const& repo, std::error_code& ec) const override {
				return repo.lookup<cov::files>(file_list_, ec);
			}
			sys_seconds collect_time_utc() const noexcept override { return collect_time_utc_; }
			std::string_view props_json() const noexcept override { return props_json_; }
			io::v1::coverage_stats const& stats() const noexcept override { return stats_; }

		private:
			git::oid oid_;
			git::oid file_list_;
			sys_seconds collect_time_utc_;
			std::string props_json_;
			io::v1::coverage_stats stats_;
		};
	}  // namespace

	ref_ptr<build> build::create(git::oid_view oid,
	                             git::oid_view file_list,
	                             sys_seconds collect_time_utc,
	                             std::string_view props_json,
	                             io::v1::coverage_stats const& stats) {
		return make_ref<impl>(oid, file_list, collect_time_utc, props_json, stats);
	}
}  // namespace cov
