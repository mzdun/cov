// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/report.hh>
#include <cov/repository.hh>
#include <string>

namespace cov {
	namespace {
		struct impl : counted_impl<cov::build> {
			explicit impl(git::oid_view oid, cov::build::info const& nfo)
			    : oid_{oid.oid()}, props_json_{cov::report::builder::normalize(nfo.props_json)}, info_{nfo} {
				// the text is not a part of this object
				info_.props_json = {};
			}

			git::oid const& oid() const noexcept override { return oid_; }
			git::oid const* git_id() const noexcept override { return non_zero(info_.git_id); }
			ref_ptr<commit_info> git(repository const& repo, std::error_code& ec) const override {
				// v1 build does not know anything about the commit
				if (!git_id()) return {};
				return repo.lookup<commit_info>(info_.git_id, ec);
			}
			git::oid const* files_id() const noexcept override { return non_zero(info_.files_id); }
			git::oid const* hits() const noexcept override { return non_zero(info_.hits); }
			ref_ptr<cov::files> files(repository const& repo, std::error_code& ec) const override {
				return repo.lookup<cov::files>(info_.files_id, ec);
			}
			sys_seconds collect_time_utc() const noexcept override { return info_.collect_time_utc; }
			std::string_view props_json() const noexcept override { return props_json_; }
			io::v1::coverage_stats const& stats() const noexcept override { return info_.stats; }

		private:
			static git::oid const* non_zero(git::oid const& id) noexcept { return id.is_zero() ? nullptr : &id; }

			git::oid oid_{};
			std::string props_json_{};
			cov::build::info info_{};
		};
	}  // namespace

	ref_ptr<build> build::create(git::oid_view oid, info const& nfo) { return make_ref<impl>(oid, nfo); }
}  // namespace cov
