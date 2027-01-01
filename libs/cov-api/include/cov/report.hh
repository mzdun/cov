// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <chrono>
#include <cov/git2/oid.hh>
#include <cov/io/types.hh>
#include <cov/object.hh>
#include <map>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

namespace git {
	struct commit;
}  // namespace git

namespace cov {
	struct repository;

	// Goes before the digits of hits, so they cannot be mistaken for an id of an
	// object. This is not a pattern.
	inline constexpr std::string_view hits_prefix{"#!.*/"};

	struct object_with_id : object {
		bool is_object_with_id() const noexcept final { return true; }
		virtual git::oid const& oid() const noexcept = 0;
	};

	// Some of the objects below are stored either on their own or inside of
	// another object. The owner of such an object has two accessors: *_id(),
	// which is nullptr if there is nothing to look up in the database, and one
	// returning the whole object, regardless of where it came from.

	// The branch and a copy of the information from the git commit.
	struct commit_info : object {
		struct person {
			std::string_view name{};
			std::string_view email{};
			sys_seconds date{};
			std::chrono::minutes utc_offset{};
		};

		obj_type type() const noexcept override { return obj_commit_info; };
		bool is_commit_info() const noexcept final { return true; }
		// nullptr, if this object is a part of a report, or is not written yet
		virtual git::oid const* oid() const noexcept = 0;
		virtual git::oid const& commit_id() const noexcept = 0;
		virtual std::string_view branch() const noexcept = 0;
		virtual person author() const noexcept = 0;
		virtual person committer() const noexcept = 0;
		// encoding of persons and message; empty means UTF-8
		virtual std::string_view encoding() const noexcept = 0;
		virtual std::string_view message() const noexcept = 0;
		// "{name} <{email}> {timestamp} {offset}", as it is in the git commit;
		// it is the source for the persons above, but it can be malformed
		virtual std::string_view author_line() const noexcept = 0;
		virtual std::string_view committer_line() const noexcept = 0;

		// For showing only: a copy with the persons and the message in UTF-8 and
		// with no encoding, or the same object, if there is nothing to convert.
		// The copy keeps the oid, but must not be written
		static ref_ptr<commit_info> in_utf8(ref_ptr<commit_info> const& commit);

		// Copied from the commit byte by byte
		static ref_ptr<commit_info> from(git::commit const& commit, std::string_view branch);
		static ref_ptr<commit_info> from_lines(git::oid_view oid,
		                                       git::oid_view commit,
		                                       std::string_view branch,
		                                       std::string_view author_line,
		                                       std::string_view committer_line,
		                                       std::string_view encoding,
		                                       std::string_view message);
		static ref_ptr<commit_info> create(git::oid_view commit,
		                                   std::string_view branch,
		                                   person const& author,
		                                   person const& committer,
		                                   std::string_view encoding,
		                                   std::string_view message);
	};

	struct report : object_with_id {
		using property = std::variant<std::string, long long, bool>;
		struct build {
			virtual ~build();
			virtual git::oid const& build_id() const noexcept = 0;
			// nullptr, if it can be only read from the build itself
			virtual git::oid const* files_id() const noexcept = 0;
			// What was visited, without the number of visits. This is not an id
			// of any object, it can be only compared. nullptr in v1
			virtual git::oid const* hits() const noexcept = 0;
			virtual std::string_view props_json() const noexcept = 0;
			virtual io::v1::coverage_stats const& stats() const noexcept = 0;
			static std::map<std::string, property> properties(std::string_view props);
		};

		obj_type type() const noexcept override { return obj_report; };
		bool is_report() const noexcept final { return true; }
		// nullptr, if this is the first report
		virtual git::oid const* parent_id() const noexcept = 0;
		virtual git::oid const* git_id() const noexcept = 0;
		virtual ref_ptr<commit_info> git(repository const&, std::error_code&) const = 0;
		virtual ref_ptr<cov::files> files(repository const&, std::error_code&) const = 0;
		virtual sys_seconds add_time_utc() const noexcept = 0;
		// Only if the builds were changed after the report was added
		virtual std::optional<sys_seconds> update_time_utc() const noexcept = 0;
		virtual io::v1::coverage_stats const& stats() const noexcept = 0;
		virtual std::span<std::unique_ptr<build> const> entries() const noexcept = 0;

		// nullptr, if there are no builds, or if there is more than one; only
		// with a single build its list of files is the list of the report
		build const* single_build() const noexcept {
			auto const builds = entries();
			return builds.size() == 1 ? builds.front().get() : nullptr;
		}

		struct info {
			// A zero oid means there is none
			git::oid parent_id{};
			git::oid git_id{};
			sys_seconds add_time_utc{};
			std::optional<sys_seconds> update_time_utc{};
			io::v1::coverage_stats stats{};
		};

		static ref_ptr<report> create(info const& nfo, std::vector<std::unique_ptr<build>>&& builds) {
			return create(git::oid{}, nfo, std::move(builds));
		}
		static ref_ptr<report> create(git::oid_view oid, info const& nfo, std::vector<std::unique_ptr<build>>&& builds);

		// Report with the commit inside; a zero oid in parent means there is none
		static ref_ptr<report> create(git::oid_view parent,
		                              ref_ptr<commit_info> const& commit,
		                              sys_seconds add_time_utc,
		                              io::v1::coverage_stats const& stats,
		                              std::vector<std::unique_ptr<build>>&& builds) {
			return create(git::oid{}, parent, commit, add_time_utc, stats, std::move(builds));
		}

		static ref_ptr<report> create(git::oid_view oid,
		                              git::oid_view parent,
		                              ref_ptr<commit_info> const& commit,
		                              sys_seconds add_time_utc,
		                              io::v1::coverage_stats const& stats,
		                              std::vector<std::unique_ptr<build>>&& reports);

		class builder {
		public:
			struct info {
				git::oid build_id{};
				git::oid files_id{};
				git::oid hits{};
				std::string_view props{};
				io::v1::coverage_stats stats{};
			};
			builder& add(std::unique_ptr<build>&&);
			// A zero oid in files_id or hits means it is not known
			builder& add_nfo(info const& nfo);
			builder& add(git::oid_view build_id,
			             git::oid_view files_id,
			             std::string_view props,
			             io::v1::coverage_stats stats);
			bool remove(std::string_view props);
			std::vector<std::unique_ptr<build>> release();
			std::map<std::string, std::unique_ptr<build>> const& debug() const noexcept { return entries_; }

			// Both return the only way to write the properties: sorted by key
			// and separated with a comma and a space
			static std::string properties(std::span<std::string const> const& propset);
			static std::string normalize(std::string_view props);

		private:
			std::map<std::string, std::unique_ptr<build>> entries_{};
		};
	};

	struct build : object_with_id {
		obj_type type() const noexcept override { return obj_build; };
		bool is_build() const noexcept final { return true; }
		virtual git::oid const* git_id() const noexcept = 0;
		// nullptr without an error, if the build does not know its commit
		virtual ref_ptr<commit_info> git(repository const&, std::error_code&) const = 0;
		virtual git::oid const* files_id() const noexcept = 0;
		// see report::build
		virtual git::oid const* hits() const noexcept = 0;
		virtual ref_ptr<cov::files> files(repository const&, std::error_code&) const = 0;
		virtual sys_seconds collect_time_utc() const noexcept = 0;
		virtual std::string_view props_json() const noexcept = 0;
		virtual io::v1::coverage_stats const& stats() const noexcept = 0;

		struct info {
			// A zero oid means it is not known
			git::oid git_id{};
			git::oid files_id{};
			git::oid hits{};
			sys_seconds collect_time_utc{};
			std::string_view props_json{};
			io::v1::coverage_stats stats{};
		};

		static ref_ptr<build> create(info const& nfo) { return create(git::oid{}, nfo); }
		static ref_ptr<build> create(git::oid_view oid, info const& nfo);
	};

	// Everything there is to know about coverage of a single file; each of the
	// ids is nullptr, if the file does not have this kind of data.
	struct file_coverage : object {
		obj_type type() const noexcept override { return obj_file_coverage; };
		bool is_file_coverage() const noexcept final { return true; }
		// nullptr, if this object is a part of files, or is not written yet
		virtual git::oid const* oid() const noexcept = 0;
		virtual io::v1::coverage_stats const& stats() const noexcept = 0;
		virtual git::oid const* contents_id() const noexcept = 0;
		virtual git::oid const* lines_id() const noexcept = 0;
		virtual git::oid const* functions_id() const noexcept = 0;
		virtual git::oid const* branches_id() const noexcept = 0;

		// A zero oid means there is no such data
		static ref_ptr<file_coverage> create(io::v1::coverage_stats const& stats,
		                                     git::oid_view contents,
		                                     git::oid_view lines,
		                                     git::oid_view functions,
		                                     git::oid_view branches) {
			return create(git::oid{}, stats, contents, lines, functions, branches);
		}

		static ref_ptr<file_coverage> create(git::oid_view oid,
		                                     io::v1::coverage_stats const& stats,
		                                     git::oid_view contents,
		                                     git::oid_view lines,
		                                     git::oid_view functions,
		                                     git::oid_view branches);
	};

	struct files : object_with_id {
		struct entry {
			virtual ~entry();
			virtual std::string_view path() const noexcept = 0;
			virtual io::v1::coverage_stats const& stats() const noexcept = 0;
			virtual git::oid const* coverage_id() const noexcept = 0;
			virtual ref_ptr<file_coverage> coverage(repository const&, std::error_code&) const = 0;
			// Both return nullptr without an error, if there is no such data
			virtual ref_ptr<line_coverage> load_lines(repository const&, std::error_code&) const = 0;
			virtual ref_ptr<function_coverage> load_functions(repository const&, std::error_code&) const = 0;
			// Functions to calculate stats().functions from, if the stored
			// value cannot be trusted; nullptr otherwise
			virtual git::oid const* recount_functions_id() const noexcept = 0;
			virtual std::vector<std::byte> get_contents(repository const&, std::error_code&) const noexcept = 0;
		};

		obj_type type() const noexcept override { return obj_files; };
		bool is_files() const noexcept final { return true; }
		virtual std::span<std::unique_ptr<entry> const> entries() const noexcept = 0;
		virtual entry const* by_path(std::string_view path) const noexcept = 0;

		// Coverage of many builds as one list, without an id. A file must have the
		// same contents everywhere, except for the line endings; if it does not,
		// this is a different_contents error and mismatched gets the path
		static ref_ptr<files> merge(std::span<ref_ptr<files> const> lists,
		                            repository const& repo,
		                            std::error_code& ec,
		                            std::string* mismatched = nullptr);

		static ref_ptr<files> create(git::oid_view oid, std::vector<std::unique_ptr<entry>>&&);
		static ref_ptr<files> create(std::vector<std::unique_ptr<entry>>&& entries) {
			return create(git::oid{}, std::move(entries));
		}

		class builder {
		public:
			struct info {
				std::string_view path{};
				io::v1::coverage_stats stats{};
				git::oid contents{};
				git::oid line_coverage{};
				git::oid function_coverage{};
				git::oid branch_coverage{};
			};
			builder& add(std::unique_ptr<entry>&&);
			builder& add(std::string_view path,
			             io::v1::coverage_stats const& stats,
			             git::oid_view contents,
			             git::oid_view line_coverage,
			             git::oid_view function_coverage,
			             git::oid_view branch_coverage);
			// The rest is read from the file_coverage, once it is needed
			builder& add(std::string_view path, io::v1::coverage_stats const& stats, git::oid_view coverage_id);
			builder& add_nfo(info const& nfo) {
				return add(nfo.path, nfo.stats, nfo.contents, nfo.line_coverage, nfo.function_coverage,
				           nfo.branch_coverage);
			}
			bool remove(std::string_view path);
			ref_ptr<files> extract(git::oid_view oid);
			std::vector<std::unique_ptr<entry>> release();

		private:
			std::map<std::string_view, std::unique_ptr<entry>> entries_{};
		};
	};

	struct line_coverage : object {
		obj_type type() const noexcept override { return obj_line_coverage; };
		bool is_line_coverage() const noexcept final { return true; }
		virtual std::uint32_t line_count() const noexcept = 0;
		// Consecutive lines, starting from line 1; irrelevant lines from the
		// end of the file are only visible in the line_count
		virtual std::span<io::v1::coverage const> coverage() const noexcept = 0;

		// The same lines, but nothing is visited more than once
		ref_ptr<line_coverage> hits() const;
		io::v1::stats stats() const noexcept;

		// A line is relevant, if it is relevant in any of the sources
		static ref_ptr<line_coverage> merge(std::span<ref_ptr<line_coverage> const> sources);

		static ref_ptr<line_coverage> create(std::uint32_t line_count, std::vector<io::v1::coverage>&&);
	};

	struct function_coverage : object {
		struct entry {
			virtual ~entry();
			virtual std::string_view name() const noexcept = 0;
			virtual std::string_view demangled_name() const noexcept = 0;
			virtual std::uint32_t count() const noexcept = 0;
			// Lines and columns are counted from 1; 0 is a missing value
			virtual io::v1::text_pos const& start() const noexcept = 0;
			virtual io::v1::text_pos const& end() const noexcept = 0;
		};

		struct function_pos {
			io::v1::text_pos start{};
			io::v1::text_pos end{};

			auto operator<=>(function_pos const&) const noexcept = default;
		};
		struct function_name {
			std::string link{};
			std::string demangled{};
			unsigned count{};

			auto operator<=>(function_name const&) const noexcept = default;
		};

		struct function {
			function_pos pos{};
			std::vector<function_name> names{};
			unsigned count{};

			auto operator<=>(function const&) const noexcept = default;
		};

		struct function_iterator {
			function_iterator() = delete;
			function_iterator(std::vector<function> const& functions) : it_{functions.begin()}, end_{functions.end()} {}

			template <typename Callback>
			void before(std::uint32_t line, Callback&& cb) {
				while (it_ != end_ && it_->pos.start.line < line)
					cb(*it_++);
			}

			template <typename Callback>
			void at(std::uint32_t line, Callback&& cb) {
				while (it_ != end_ && it_->pos.start.line < line)
					++it_;
				while (it_ != end_ && it_->pos.start.line == line) {
					cb(*it_++);
				}
			}

			template <typename Callback>
			void rest(Callback&& cb) {
				while (it_ != end_)
					cb(*it_++);
			}

		private:
			std::vector<function>::const_iterator it_;
			std::vector<function>::const_iterator end_;
		};

		obj_type type() const noexcept override { return obj_function_coverage; };
		bool is_function_coverage() const noexcept final { return true; }
		virtual std::span<std::unique_ptr<entry> const> entries() const noexcept = 0;
		std::vector<function> merge_aliases() const;

		// The same functions, but nothing is visited more than once
		ref_ptr<function_coverage> hits() const;
		// Counts the positions and not the names
		io::v1::stats stats() const;

		static ref_ptr<function_coverage> merge(std::span<ref_ptr<function_coverage> const> sources);

		static ref_ptr<function_coverage> create(std::vector<std::unique_ptr<entry>>&&);

		class builder {
		public:
			struct info {
				std::string_view name{};
				std::string_view demangled_name{};
				std::uint32_t count{};
				io::v1::text_pos start{};
				io::v1::text_pos end{};
			};
			builder& add(std::unique_ptr<entry>&&);
			builder& add(std::string_view name,
			             std::string_view demangled_name,
			             std::uint32_t count,
			             io::v1::text_pos const& start,
			             io::v1::text_pos const& end);
			builder& add_nfo(info const& nfo) {
				return add(nfo.name, nfo.demangled_name, nfo.count, nfo.start, nfo.end);
			}
			ref_ptr<function_coverage> extract();
			std::vector<std::unique_ptr<entry>> release();

			void reserve(size_t count) { entries_.reserve(count); }

			// Sorted by the position and names; items different only by the
			// count are replaced with one, with a sum of the counts
			static std::vector<info> sorted_and_merged(std::vector<info>&& items);

		private:
			std::vector<std::unique_ptr<entry>> entries_{};
		};
	};
}  // namespace cov
