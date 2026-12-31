// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/git2/blob.hh>
#include <cov/memory.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <string>
#include <utility>
#include <vector>

namespace cov {
	namespace {
		struct coverage_impl : counted_impl<cov::file_coverage> {
			coverage_impl(git::oid_view oid,
			              io::v1::coverage_stats const& stats,
			              git::oid_view contents,
			              git::oid_view lines,
			              git::oid_view functions,
			              git::oid_view branches)
			    : oid_{oid.oid()}
			    , stats_{stats}
			    , contents_{contents.oid()}
			    , lines_{lines.oid()}
			    , functions_{functions.oid()}
			    , branches_{branches.oid()} {}

			git::oid const* oid() const noexcept override { return non_zero(oid_); }
			io::v1::coverage_stats const& stats() const noexcept override { return stats_; }
			git::oid const* contents_id() const noexcept override { return non_zero(contents_); }
			git::oid const* lines_id() const noexcept override { return non_zero(lines_); }
			git::oid const* functions_id() const noexcept override { return non_zero(functions_); }
			git::oid const* branches_id() const noexcept override { return non_zero(branches_); }

		private:
			static git::oid const* non_zero(git::oid const& id) noexcept { return id.is_zero() ? nullptr : &id; }

			git::oid oid_{};
			io::v1::coverage_stats stats_{};
			git::oid contents_{};
			git::oid lines_{};
			git::oid functions_{};
			git::oid branches_{};
		};

		template <typename Object>
		ref_ptr<Object> optional_lookup(repository const& repo, git::oid const* id, std::error_code& ec) {
			if (!id) return {};
			return repo.lookup<Object>(*id, ec);
		}

		std::vector<std::byte> contents_of(repository const& repo,
		                                   file_coverage const& coverage,
		                                   std::string const& path,
		                                   std::error_code& ec) {
			auto const* contents = coverage.contents_id();
			auto const obj = repo.lookup<cov::blob>(contents ? *contents : git::oid{}, ec);
			if (!obj || ec) return {};
			auto blob = obj->peek().filtered(path.c_str(), ec);
			if (ec) return {};
			auto const data = git::bytes{blob};
			auto result = std::vector<std::byte>{data.begin(), data.end()};
			git_buf_dispose(&blob);
			return result;
		}

		// Everything is a part of files
		struct entry_impl : cov::files::entry {
			entry_impl(std::string_view path,
			           io::v1::coverage_stats const& stats,
			           git::oid_view contents,
			           git::oid_view line_coverage,
			           git::oid_view function_coverage,
			           git::oid_view branch_coverage)
			    : path_{path.data(), path.size()}
			    , coverage_{file_coverage::create(stats, contents, line_coverage, function_coverage, branch_coverage)} {
			}

			~entry_impl() = default;
			std::string_view path() const noexcept override { return path_; }
			io::v1::coverage_stats const& stats() const noexcept override { return coverage_->stats(); }
			git::oid const* coverage_id() const noexcept override { return coverage_->oid(); }
			ref_ptr<file_coverage> coverage(repository const&, std::error_code&) const override { return coverage_; }
			ref_ptr<cov::line_coverage> load_lines(repository const& repo, std::error_code& ec) const override {
				return optional_lookup<cov::line_coverage>(repo, coverage_->lines_id(), ec);
			}
			ref_ptr<cov::function_coverage> load_functions(repository const& repo, std::error_code& ec) const override {
				return optional_lookup<cov::function_coverage>(repo, coverage_->functions_id(), ec);
			}
			// Stats in some of the v1 reports count names and not positions
			git::oid const* recount_functions_id() const noexcept override { return coverage_->functions_id(); }
			std::vector<std::byte> get_contents(repository const& repo, std::error_code& ec) const noexcept override {
				return contents_of(repo, *coverage_, path_, ec);
			}

		private:
			std::string path_{};
			ref_ptr<file_coverage> coverage_{};
		};

		// Files have only a path, stats and an id of the rest
		struct linked_entry_impl : cov::files::entry {
			linked_entry_impl(std::string_view path, io::v1::coverage_stats const& stats, git::oid_view coverage_id)
			    : path_{path.data(), path.size()}, stats_{stats}, coverage_id_{coverage_id.oid()} {}

			std::string_view path() const noexcept override { return path_; }
			io::v1::coverage_stats const& stats() const noexcept override { return stats_; }
			git::oid const* coverage_id() const noexcept override { return &coverage_id_; }
			ref_ptr<file_coverage> coverage(repository const& repo, std::error_code& ec) const override {
				return repo.lookup<file_coverage>(coverage_id_, ec);
			}
			ref_ptr<cov::line_coverage> load_lines(repository const& repo, std::error_code& ec) const override {
				auto const obj = coverage(repo, ec);
				if (!obj || ec) return {};
				return optional_lookup<cov::line_coverage>(repo, obj->lines_id(), ec);
			}
			ref_ptr<cov::function_coverage> load_functions(repository const& repo, std::error_code& ec) const override {
				auto const obj = coverage(repo, ec);
				if (!obj || ec) return {};
				return optional_lookup<cov::function_coverage>(repo, obj->functions_id(), ec);
			}
			git::oid const* recount_functions_id() const noexcept override { return nullptr; }
			std::vector<std::byte> get_contents(repository const& repo, std::error_code& ec) const noexcept override {
				auto const obj = coverage(repo, ec);
				if (!obj || ec) return {};
				return contents_of(repo, *obj, path_, ec);
			}

		private:
			std::string path_{};
			io::v1::coverage_stats stats_{};
			git::oid coverage_id_{};
		};

		struct impl : counted_impl<cov::files> {
			explicit impl(git::oid_view id, std::vector<std::unique_ptr<entry>>&& files)
			    : id_{id.oid()}, files_{std::move(files)} {}

			git::oid const& oid() const noexcept override { return id_; };
			std::span<std::unique_ptr<entry> const> entries() const noexcept override { return files_; }

			entry const* by_path(std::string_view path) const noexcept override {
				for (auto const& entry : files_) {
					if (entry->path() == path) return entry.get();
				}
				return nullptr;
			}

		private:
			git::oid id_{};
			std::vector<std::unique_ptr<entry>> files_{};
		};
	}  // namespace

	ref_ptr<file_coverage> file_coverage::create(git::oid_view oid,
	                                             io::v1::coverage_stats const& stats,
	                                             git::oid_view contents,
	                                             git::oid_view lines,
	                                             git::oid_view functions,
	                                             git::oid_view branches) {
		return make_ref<coverage_impl>(oid, stats, contents, lines, functions, branches);
	}

	files::entry::~entry() {}

	ref_ptr<files> files::create(git::oid_view oid, std::vector<std::unique_ptr<files::entry>>&& entries) {
		return make_ref<impl>(oid, std::move(entries));
	}

	files::builder& files::builder::add(std::unique_ptr<entry>&& entry) {
		auto const filename = entry->path();
		entries_[filename] = std::move(entry);
		return *this;
	}

	files::builder& files::builder::add(std::string_view path,
	                                    io::v1::coverage_stats const& stats,
	                                    git::oid_view contents,
	                                    git::oid_view line_coverage,
	                                    git::oid_view function_coverage,
	                                    git::oid_view branch_coverage) {
		return add(mk_unique<entry_impl>(path, stats, contents, line_coverage, function_coverage, branch_coverage));
	}

	files::builder& files::builder::add(std::string_view path,
	                                    io::v1::coverage_stats const& stats,
	                                    git::oid_view coverage_id) {
		return add(mk_unique<linked_entry_impl>(path, stats, coverage_id));
	}

	bool files::builder::remove(std::string_view path) {
		auto it = entries_.find(path);
		if (it == entries_.end()) return false;
		entries_.erase(it);
		return true;
	}

	ref_ptr<files> files::builder::extract(git::oid_view oid) { return files::create(oid, release()); }

	std::vector<std::unique_ptr<files::entry>> files::builder::release() {
		std::vector<std::unique_ptr<files::entry>> entries{};
		entries.reserve(entries_.size());
		std::transform(std::move_iterator(entries_.begin()), std::move_iterator(entries_.end()),
		               std::back_inserter(entries), [](auto&& pair) { return std::move(pair.second); });
		entries_.clear();
		return entries;
	}
}  // namespace cov
