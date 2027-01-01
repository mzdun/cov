// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <charconv>
#include <cov/memory.hh>
#include <cov/repository.hh>
#include <memory>
#include <span>
#include "internal_environment.hh"

using namespace std::literals;

namespace cov::placeholder {
	namespace {
		// Objects, which do not need to look for their parts in the database,
		// can be presented without any repository
		cov::repository const& repo_or_none(cov::repository const* repo) {
			static cov::repository const none{};
			return repo ? *repo : none;
		}

		class file_facade : public object_facade {
		public:
			file_facade(cov::files::entry const* data, cov::repository const* repo) : data_{data} {
				if (!data_) return;
				std::error_code ec{};
				coverage_ = data_->coverage(repo_or_none(repo), ec);
				if (ec) coverage_.reset();
			}

			io::v1::coverage_stats const* stats() noexcept override { return data_ ? &data_->stats() : nullptr; }

		protected:
			std::span<id_name const> stored_ids() const noexcept override {
				static constexpr id_name ids[] = {
				    {'R', "coverage"sv},  {'C', "contents"sv}, {'L', "lines"sv},
				    {'f', "functions"sv}, {'B', "branches"sv},
				};
				return ids;
			}

			git::oid const* id_from(char letter) noexcept override {
				if (!coverage_) return nullptr;
				switch (letter) {
					case 'R':
						return coverage_->oid();
					case 'C':
						return coverage_->contents_id();
					case 'L':
						return coverage_->lines_id();
					case 'f':
						return coverage_->functions_id();
					case 'B':
						return coverage_->branches_id();
				}
				return nullptr;
			}

		private:
			cov::files::entry const* data_{};
			ref_ptr<cov::file_coverage> coverage_{};
		};

		class files_facade : public object_facade {
		public:
			files_facade(ref_ptr<cov::files> const& data) : data_{data} {}

		protected:
			std::span<id_name const> stored_ids() const noexcept override {
				static constexpr id_name ids[] = {{'R', "files"sv}};
				return ids;
			}

			git::oid const* id_from(char letter) noexcept override {
				return data_ && letter == 'R' ? &data_->oid() : nullptr;
			}

		private:
			ref_ptr<cov::files> data_{};
		};

		class build_facade : public object_facade {
		public:
			build_facade(cov::report::build const* short_view,
			             ref_ptr<cov::build> const& full_view,
			             ref_ptr<cov::commit_info> const& commit,
			             cov::repository const* repo)
			    : data_{full_view}, short_view_{short_view}, commit_{commit}, repo_{repo} {}

			std::unique_ptr<object_list> loop(std::string_view) override { return {}; }

			bool condition(std::string_view ref) override {
				if (ref == "prop"sv || ref.empty()) {
					std::string_view props = props_json();
					auto const properties = cov::report::build::properties(props);
					return !properties.empty();
				}
				return object_facade::condition(ref);
			}

			iterator props(iterator out,
			               bool wrapped,
			               bool magic_colors,
			               unsigned indent,
			               internal_environment& env) override {
				std::string_view props = props_json();
				auto const properties = cov::report::build::properties(props);
				return context{this}.format_properties(out, env, wrapped, magic_colors, indent, properties);
			}
			sys_seconds added() noexcept override {
				ensure_data();
				return data_ ? data_->collect_time_utc() : sys_seconds{};
			}
			io::v1::coverage_stats const* stats() noexcept override {
				return data_ ? &data_->stats() : short_view_ ? &short_view_->stats() : nullptr;
			}

		protected:
			std::span<id_name const> stored_ids() const noexcept override {
				static constexpr id_name ids[] = {
				    {'R', "build"sv},
				    {'g', "git"sv},
				    {'F', "visits"sv},
				    {'h', "hits"sv},
				};
				return ids;
			}

			git::oid const* id_from(char letter) noexcept override {
				switch (letter) {
					case 'R':
						return data_ ? &data_->oid() : short_view_ ? &short_view_->build_id() : nullptr;
					case 'g':
						ensure_data();
						return data_ ? data_->git_id() : nullptr;
					case 'F':
						return files_id();
					case 'h':
						return hits();
					case 'G':
						ensure_commit();
						return commit_ ? &commit_->commit_id() : nullptr;
				}
				return nullptr;
			}

		private:
			git::oid const* files_id() noexcept {
				auto const* files_id = short_view_ ? short_view_->files_id() : nullptr;
				if (files_id) return files_id;
				ensure_data();
				return data_ ? data_->files_id() : nullptr;
			}

			git::oid const* hits() noexcept {
				if (short_view_) return short_view_->hits();
				return data_ ? data_->hits() : nullptr;
			}

			void ensure_commit() noexcept {
				if (commit_) return;
				ensure_data();
				if (!data_) return;
				std::error_code ec{};
				commit_ = data_->git(repo_or_none(repo_), ec);
				if (ec) commit_.reset();
			}

			void ensure_data() noexcept {
				if (data_) return;
				if (!short_view_ || !repo_) return;
				std::error_code ec{};
				data_ = repo_->lookup<cov::build>(short_view_->build_id(), ec);
				if (ec) data_.reset();
			}

			std::string_view props_json() {
				if (data_)
					return data_->props_json();
				else if (short_view_)
					return short_view_->props_json();
				return {};
			}

			ref_ptr<cov::build> data_{};
			cov::report::build const* short_view_{};
			// either from the report around this build, or from the build itself
			ref_ptr<cov::commit_info> commit_{};
			cov::repository const* repo_{};
		};

		class report_facade : public object_facade {
		public:
			report_facade(ref_ptr<cov::report> const& data, cov::repository const* repo) : data_{data}, repo_{repo} {}

			std::unique_ptr<object_list> loop(std::string_view ref) override {
				if (ref == "B"sv || ref == "build"sv) {
					return mk_unique<build_list>(data_, commit_, repo_);
				}
				return {};
			}

			iterator refs(iterator out,
			              bool wrapped,
			              bool magic_colors,
			              unsigned indent,
			              internal_environment& env) override {
				return env.client->names.format(out, id('R'), wrapped, magic_colors, indent, this, env);
			}
			sys_seconds added() noexcept override { return data_ ? data_->add_time_utc() : sys_seconds{}; }
			io::v1::coverage_stats const* stats() noexcept override { return data_ ? &data_->stats() : nullptr; }
			git_commit_view const* git() noexcept override { return commit_ ? &view_ : nullptr; }

		protected:
			std::span<id_name const> stored_ids() const noexcept override {
				static constexpr id_name ids[] = {{'R', "report"sv}, {'P', "parent"sv}, {'g', "git"sv}};
				return ids;
			}

			git::oid const* id_from(char letter) noexcept override {
				if (!data_) return nullptr;
				switch (letter) {
					case 'R':
						return &data_->oid();
					case 'P':
						return data_->parent_id();
					case 'g':
						return data_->git_id();
					case 'G':
						return commit_ ? &commit_->commit_id() : nullptr;
					case 'F': {
						auto const* build = data_->single_build();
						return build ? build->files_id() : nullptr;
					}
				}
				return nullptr;
			}

		private:
			ref_ptr<cov::commit_info> load_commit() const {
				if (!data_) return {};
				std::error_code ec{};
				auto result = data_->git(repo_or_none(repo_), ec);
				if (ec) result.reset();
				return cov::commit_info::in_utf8(result);
			}

			git_commit_view setup_view() const noexcept {
				if (!commit_) return {};
				return git_commit_view::from(*commit_);
			}

			class build_list : public object_list {
			public:
				build_list(ref_ptr<cov::report> const& data,
				           ref_ptr<cov::commit_info> const& commit,
				           cov::repository const* repo)
				    : data_{data}, commit_{commit}, repo_{repo} {}
				std::unique_ptr<struct object_facade> next() override {
					auto const& entries = data_->entries();
					if (index_ >= entries.size()) return {};
					auto const& entry = entries[index_];
					++index_;
					return mk_unique<build_facade>(entry.get(), nullptr, commit_, repo_);
				}

			private:
				size_t index_{0};
				ref_ptr<cov::report> data_{};
				ref_ptr<cov::commit_info> commit_{};
				cov::repository const* repo_{};
			};

			ref_ptr<cov::report> data_{};
			cov::repository const* repo_{};
			// view_ has only string_views, commit_ keeps the texts alive
			ref_ptr<cov::commit_info> commit_{load_commit()};
			git_commit_view view_{setup_view()};
		};

		class commit_facade : public object_facade {
		public:
			explicit commit_facade(ref_ptr<cov::commit_info> const& data)
			    : data_{cov::commit_info::in_utf8(data)}, view_{git_commit_view::from(*data_)} {}

			git_commit_view const* git() noexcept override { return &view_; }

		protected:
			std::span<id_name const> stored_ids() const noexcept override {
				static constexpr id_name ids[] = {{'R', "git"sv}, {'G', "commit"sv}};
				return ids;
			}

			git::oid const* id_from(char letter) noexcept override {
				if (letter == 'R') return data_->oid();
				return letter == 'G' ? &data_->commit_id() : nullptr;
			}

		private:
			ref_ptr<cov::commit_info> data_{};
			git_commit_view view_{};
		};
	}  // namespace

	object_list::~object_list() = default;

	object_facade::~object_facade() = default;

	std::string_view object_facade::label(char digit) const noexcept {
		auto const ids = stored_ids();
		if (digit < '1' || digit > '9') return {};
		auto const index = static_cast<size_t>(digit - '1');
		return index < ids.size() ? ids[index].label : std::string_view{};
	}

	git::oid const* object_facade::id(char digit_or_letter) noexcept {
		auto letter = digit_or_letter;
		if (letter >= '1' && letter <= '9') {
			auto const ids = stored_ids();
			auto const index = static_cast<size_t>(letter - '1');
			if (index >= ids.size()) return nullptr;
			letter = ids[index].letter;
		}
		auto const* result = id_from(letter);
		return result && !result->is_zero() ? result : nullptr;
	}

	std::string_view object_facade::id_prefix(char digit_or_letter) const noexcept {
		auto const is_hits = digit_or_letter == 'h' || label(digit_or_letter) == "hits"sv;
		return is_hits ? hits_prefix : std::string_view{};
	}

	std::unique_ptr<object_list> object_facade::loop(std::string_view) { return {}; }

	bool object_facade::condition(std::string_view ref) {
#define STATS(REF, OBJ)                        \
	if (ref == REF) {                          \
		auto const* info = stats();            \
		return info && info->OBJ.relevant > 0; \
	}
		if (ref == "pT"sv) {
			return !!stats();
		}
		if (ref == "pL"sv) {
			auto const* info = stats();
			return info && info->lines_total > 0;
		}
		STATS("pTL"sv, lines);
		STATS("pTF"sv, functions);
		STATS("pTB"sv, branches);
		if (ref.size() == 2 && ref.front() == 'H') {
			return !!id(ref.back());
		}
		if (ref == "rd"sv) {
			return added() != sys_seconds{};
		}
		if (ref == "git"sv) {
			return !!git();
		}
		auto const list = loop(ref);
		return list && list->next();
	}

	iterator object_facade::refs(iterator out, bool, bool, unsigned, internal_environment&) { return out; }

	iterator object_facade::props(iterator out, bool, bool, unsigned, internal_environment&) { return out; }

	std::chrono::sys_seconds object_facade::added() noexcept { return {}; }

	io::v1::coverage_stats const* object_facade::stats() noexcept { return nullptr; }

	git_commit_view const* object_facade::git() noexcept { return nullptr; }

	std::unique_ptr<object_facade> object_facade::present_oid(git::oid_view id, cov::repository const& repo) {
		std::error_code ec{};
		auto generic = repo.lookup<cov::object>(id, ec);
		if (!generic || ec) return {};

		if (auto report = as_a<cov::report>(generic); report) {
			return present_report(report, &repo);
		}

		if (auto build = as_a<cov::build>(generic); build) {
			return present_build(build, &repo);
		}

		if (auto files = as_a<cov::files>(generic); files) {
			return present_files(files, &repo);
		}

		if (auto commit = as_a<cov::commit_info>(generic); commit) {
			return mk_unique<commit_facade>(commit);
		}

		return {};
	}
	std::unique_ptr<object_facade> object_facade::present_report(ref_ptr<cov::report> const& data,
	                                                             cov::repository const* repo) {
		return mk_unique<report_facade>(data, repo);
	}

	std::unique_ptr<object_facade> object_facade::present_build(cov::report::build const* data,
	                                                            cov::repository const* repo) {
		return mk_unique<build_facade>(data, nullptr, nullptr, repo);
	}

	std::unique_ptr<object_facade> object_facade::present_build(ref_ptr<cov::build> const& data,
	                                                            cov::repository const* repo) {
		return mk_unique<build_facade>(nullptr, data, nullptr, repo);
	}

	std::unique_ptr<object_facade> object_facade::present_files(ref_ptr<cov::files> const& data,
	                                                            cov::repository const*) {
		return mk_unique<files_facade>(data);
	}

	std::unique_ptr<object_facade> object_facade::present_file(cov::files::entry const* data,
	                                                           cov::repository const* repo) {
		return mk_unique<file_facade>(data, repo);
	}
}  // namespace cov::placeholder
