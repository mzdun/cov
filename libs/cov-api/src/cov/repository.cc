// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <cov/branch.hh>
#include <cov/git2/blob.hh>
#include <cov/git2/commit.hh>
#include <cov/git2/error.hh>
#include <cov/git2/repository.hh>
#include <cov/io/file.hh>
#include <cov/report.hh>
#include <cov/repository.hh>
#include <cov/tag.hh>
#include <cstdio>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>
#include <vector>
#include "path-utils.hh"

namespace cov {
	namespace {
		class blob_impl : public counted_impl<blob> {
		public:
			blob_impl(git::blob&& ref, cov::origin orig) : ref_{std::move(ref)}, origin_{orig} {}

			git::blob const& peek() const noexcept { return ref_; }
			git::blob peel_and_unlink() noexcept { return std::move(ref_); }
			cov::origin origin() const noexcept { return origin_; }

		private:
			git::blob ref_{};
			cov::origin origin_{};
		};

		git::config open_config(std::filesystem::path const& sysroot,
		                        std::filesystem::path const& common,
		                        std::error_code& ec) {
			auto result = git::config::open_default(sysroot, names::dot_config, "cov"sv, ec);
			if (!ec) ec = result.add_local_config(common);
			if (ec) result = nullptr;
			return result;
		}

		git::repository open_companion_git(std::filesystem::path const& cov_dir,
		                                   git::config const& cfg,
		                                   std::error_code& ec) {
			auto const in = io::fopen(cov_dir / names::gitdir_link);
			if (in) {
				auto link = in.read_line();
				if (!link.empty()) {
					return git::repository::open(cov_dir / link, ec);
				}
			}
			auto gitdir = cfg.get_path(names::core_gitdir);
			if (!gitdir) {
				ec = make_error_code(git::errc::notfound);
				return {};
			}
			return git::repository::open(cov_dir / *gitdir, ec);
		}

		path move_to_common(path const& git_dir) {
			if (git_dir.empty()) return git_dir;
			auto in = io::fopen(git_dir / names::commondir_link);
			if (!in) return git_dir;

			auto line = in.read_line();
			return std::filesystem::weakly_canonical(git_dir / make_path(line));
		}
	}  // namespace

	ref_ptr<blob> blob::wrap(git::blob&& ref, cov::origin orig) { return make_ref<blob_impl>(std::move(ref), orig); }

	repository::git_repo::git_repo() = default;

	void repository::git_repo::open(std::filesystem::path const& common,
	                                std::filesystem::path const& cov_dir,
	                                git::config const& cfg,
	                                std::error_code& ec) {
		if (!ec) git_ = open_companion_git(cov_dir, cfg, ec);
		if (!ec) odb_ = git::odb::open(common / names::objects_dir, ec, git_.oid_type());
		if (!ec) local_ = git::repository::wrap(odb_, ec);
		if (ec) {
			odb_ = nullptr;
			local_ = nullptr;
			git_ = nullptr;
		}
	}

	ref_ptr<blob> repository::git_repo::lookup(git::oid_view id, std::error_code& ec) const {
		if (auto blob = git_.lookup<git::blob>(id, ec)) return cov::blob::wrap(std::move(blob), origin::git);
		if (auto blob = local_.lookup<git::blob>(id, ec)) return cov::blob::wrap(std::move(blob), origin::cov);
		return {};
	}

	std::optional<raw_object> repository::git_repo::load_raw(git::oid_view id,
	                                                         size_t character_count,
	                                                         std::error_code& ec) const {
		auto blob = git_.lookup<git::blob>(id, character_count, ec);
		if (ec == git::errc::notfound) blob = local_.lookup<git::blob>(id, character_count, ec);
		if (ec) return std::nullopt;

		auto const bytes = blob.raw();
		return raw_object{.id = blob.oid().oid(), .type = "blob"s, .contents = {bytes.begin(), bytes.end()}};
	}

	bool repository::git_repo::write(git::oid& out, git::bytes const& bytes) {
		return !odb_.write(out, bytes, GIT_OBJECT_BLOB);
	}

	repository::repository() = default;
	repository::repository(repository&&) = default;
	repository& repository::operator=(repository&&) = default;
	repository::~repository() = default;

	repository::repository(std::filesystem::path const& sysroot,
	                       std::filesystem::path const& cov_dir,
	                       std::error_code& ec)
	    : cov_dir_{cov_dir}, common_dir_{move_to_common(cov_dir)}, cfg_{open_config(sysroot, common_dir_, ec)} {
		if (!common_dir_.empty()) {
			if (!ec) git_.open(common_dir_, cov_dir_, cfg_, ec);
			if (!ec) refs_ = references::make_refs(common_dir_, cov_dir_, oid_type());
			if (!ec) db_ = backend::loose_backend(common_dir_ / names::coverage_dir, oid_type());
		}
	}

	current_head_type repository::current_head() const {
		auto const HEAD = dwim(names::HEAD);
		auto const head_ref = as_a<cov::reference>(HEAD);

		if (!head_ref) return {};

		if (head_ref->direct_target()) return {.tip = *head_ref->direct_target(), .ref = head_ref};

		auto const peeled = head_ref->peel_target();
		if (peeled->reference_type() == reference_type::loop) return {.ref = peeled};

		auto const name = peeled->shorthand();

		if (peeled->references_branch() && peeled->direct_target()) {
			return {.branch = {name.data(), name.size()}, .tip = *peeled->direct_target(), .ref = peeled};
		}
		if (peeled->references_branch()) return {.branch = {name.data(), name.size()}, .ref = peeled};

		if (peeled->direct_target()) return {.tip = *peeled->direct_target(), .ref = peeled};

		return {.ref = peeled};
	}

	bool repository::update_current_head(git::oid_view ref, current_head_type const& known) const {
		if (known.is_loop() || known != current_head()) return false;
		std::string name{};
		if (known.branch.empty()) {
			name.assign(names::HEAD);
		} else {
			name.reserve(names::heads_dir_prefix.size() + known.branch.size());
			name.append(names::heads_dir_prefix);
			name.append(known.branch);
		}
		refs_->create(name, *ref.ref);
		return true;
	}

	ref_ptr<object> repository::dwim(std::string_view name) const {
		auto ref = refs_->dwim(name);
		if (ref) {
			if (ref->references_branch()) return branch::from(std::move(ref));
			if (ref->references_tag()) return tag::from(std::move(ref));
		}
		return ref;
	}

	ref_ptr<object> repository::find_partial(std::string_view partial) const {
		git_oid oid{};
		if (git_oid_from_prefix(&oid, partial.data(), partial.size(), oid_type())) return {};
		return find_partial(oid, partial.size());
	}

	ref_ptr<object> repository::find_partial(git::oid_view in, size_t character_count) const {
		return db_->lookup<object>(in, character_count);
	}

	std::optional<raw_object> repository::load_raw(git::oid_view id,
	                                               size_t character_count,
	                                               std::error_code& ec) const {
		auto result = db_->load_raw(id, character_count, ec);
		if (ec != git::errc::notfound) return result;
		return git_.load_raw(id, character_count, ec);
	}

	ref_ptr<object> repository::lookup_object(git::oid_view id, std::error_code& ec) const {
		if (!db_) {
			ec = make_error_code(git::errc::notfound);
			return {};
		}
		if (auto report = db_->lookup_object(id)) return report;
		if (auto blob = git_.lookup(id, ec)) return blob;

		return {};
	}

	bool repository::write(git::oid& out, ref_ptr<object> const& obj) {
		if (is_a<blob>(obj)) return false;
		return db_->write(out, obj);
	}

	bool repository::calc_id(git::oid& out, ref_ptr<object> const& obj) const {
		if (is_a<blob>(obj)) return false;
		return db_->calc_id(out, obj);
	}

	namespace {
		using renames_map = std::map<std::string, commit_file_diff>;

		struct tree_step {
			renames_map renames{};
			std::vector<std::string> deleted{};
		};

		// Folds one commit's renames into the renames collected so far.
		// `composed` maps a name in the commit just processed to the name
		// it had in the oldest commit of the walk.
		void compose(renames_map& composed, tree_step const& step) {
			auto const before = composed;

			for (auto const& path : step.deleted) {
				composed.erase(path);
			}

			for (auto const& [_, info] : step.renames) {
				if (info.diff_kind == file_diff::renamed) composed.erase(info.previous_name);
			}

			for (auto const& [to, info] : step.renames) {
				auto origin = info.previous_name;
				auto kind = info.diff_kind;
				if (auto const it = before.find(info.previous_name); it != before.end()) {
					origin = it->second.previous_name;
					if (it->second.diff_kind == file_diff::copied) kind = file_diff::copied;
				}

				if (origin == to) {
					// renamed back to the original name
					composed.erase(to);
					continue;
				}

				composed[to] = {.previous_name = std::move(origin), .diff_kind = kind};
			}
		}
	}  // namespace

	std::map<std::string, commit_file_diff> repository::diff_betwen_commits(git::oid_view new_commit,
	                                                                        git::oid_view old_commit,
	                                                                        std::error_code& ec,
	                                                                        git_diff_find_options const* opts) const {
		auto const step = [&, this](git::oid_view from, git::oid_view to) -> tree_step {
			auto const older = git::commit::lookup(git_.repo(), from, ec);
			if (ec) return {};
			auto const old_tree = older.tree(ec);
			if (ec) return {};

			auto const newer = git::commit::lookup(git_.repo(), to, ec);
			if (ec) return {};
			auto const new_tree = newer.tree(ec);
			if (ec) return {};

			auto const diff = old_tree.diff_to(new_tree, git_.repo(), ec);
			if (ec) return {};

			ec = diff.find_similar(opts);
			if (ec) return {};

			tree_step result{};
			for (auto const& delta : diff.deltas()) {
				switch (delta.status) {
					case GIT_DELTA_RENAMED:
					case GIT_DELTA_COPIED:
						result.renames[delta.new_file.path] = {
						    .previous_name = delta.old_file.path,  // GCOV_EXCL_LINE -- next line is visited
						    .diff_kind = delta.status == GIT_DELTA_RENAMED ? file_diff::renamed : file_diff::copied,
						};
						break;
					case GIT_DELTA_DELETED:
						result.deleted.emplace_back(delta.old_file.path);
						break;
					default:
						break;
				}
			}
			return result;
		};

		// First-parent path from new_commit back to old_commit, newest first.
		std::vector<git::oid> path{new_commit.oid()};
		bool reached = false;
		while (path.size() <= max_rename_walk + 1) {
			if (old_commit == path.back()) {
				reached = true;
				break;
			}

			std::error_code ignore{};
			auto const commit = git::commit::lookup(git_.repo(), path.back(), ignore);
			if (ignore || git_commit_parentcount(commit.raw()) == 0) break;
			path.push_back(git::oid{*git_commit_parent_id(commit.raw(), 0)});
		}

		if (!reached) {
			auto result = step(old_commit, new_commit);
			if (ec) return {};
			return std::move(result.renames);
		}

		renames_map composed{};
		for (auto index = path.size() - 1; index > 0; --index) {
			auto const next = step(path[index], path[index - 1]);
			if (ec) return {};
			compose(composed, next);
		}

		return composed;
	}

	static bool path_sort_less(file_stats const& left, file_stats const& right) {
		if (auto cmp = left.filename <=> right.filename; cmp != 0) {
			return cmp < 0;
		}
		return left.previous_name < right.previous_name;
	}

	std::vector<file_stats> diff_file_lists(files const& newer,
	                                        files const& older,
	                                        std::map<std::string, commit_file_diff> const& renames) {
		auto const functions_from = [](files::entry const& entry) {
			auto const* id = entry.recount_functions_id();
			return id ? *id : git::oid{};
		};

		struct prev_info {
			io::v1::coverage_stats stats{};
			git::oid functions{};
			bool used{false};
		};

		std::map<std::string, prev_info, std::less<>> pool{};
		for (auto const& entry : older.entries()) {
			pool[std::string{entry->path()}] = {.stats = entry->stats(), .functions = functions_from(*entry)};
		}

		// Names a file was renamed away from; a file found under such a name
		// in the newer list is a new file, not the old one.
		std::set<std::string_view, std::less<>> moved_away{};
		for (auto const& [_, info] : renames) {
			if (info.diff_kind == file_diff::renamed) moved_away.insert(info.previous_name);
		}

		auto const take = [&pool](std::string_view path) -> prev_info const* {
			auto const it = pool.find(path);
			if (it == pool.end()) return nullptr;
			it->second.used = true;
			return &it->second;
		};

		std::vector<file_stats> result{};
		result.reserve(newer.entries().size() + pool.size());

		for (auto const& entry : newer.entries()) {
			auto const path = entry->path();
			file_stats stats{
			    .filename = std::string{path},  // GCOV_EXCL_LINE -- next line is visited
			    .current = entry->stats(),
			    .current_functions = functions_from(*entry),
			};

			prev_info const* prev = nullptr;
			if (auto const it = renames.find(stats.filename); it != renames.end()) {
				prev = take(it->second.previous_name);
				if (prev) {
					stats.previous_name = it->second.previous_name;
					stats.diff_kind = it->second.diff_kind;
				}
			} else if (!moved_away.contains(path)) {
				prev = take(path);
				if (prev) stats.diff_kind = file_diff::normal;
			}

			if (prev) {
				stats.previous = prev->stats;
				stats.previous_functions = prev->functions;
			} else {
				stats.diff_kind = file_diff::added;
			}

			result.push_back(std::move(stats));
		}

		for (auto const& [path, info] : pool) {
			if (info.used) continue;

			result.push_back({
			    .filename = path,
			    .current = {},
			    .previous = info.stats,
			    .previous_name = {},
			    .diff_kind = file_diff::deleted,
			    .current_functions = {},
			    .previous_functions = info.functions,
			});
		}

		std::stable_sort(result.begin(), result.end(), path_sort_less);
		return result;
	}

	std::vector<file_stats> repository::diff_betwen_reports(ref_ptr<report> const& newer,
	                                                        ref_ptr<report> const& older,
	                                                        std::error_code& ec,
	                                                        git_diff_find_options const* opts) const {
		auto const renames = [&, this, opts] {  // GCOV_EXCL_LINE[GCC]
			std::error_code ignore{};
			auto const new_commit = newer->git(*this, ignore);
			auto const old_commit = older->git(*this, ignore);
			if (!new_commit || !old_commit) return std::map<std::string, commit_file_diff>{};
			return this->diff_betwen_commits(new_commit->commit_id(), old_commit->commit_id(), ignore, opts);
		}();

		auto const new_files = newer->files(*this, ec);
		if (ec) return {};
		auto const old_files = older->files(*this, ec);
		if (ec) return {};

		return diff_file_lists(*new_files, *old_files, renames);
	}

	std::vector<file_stats> repository::diff_with_parent(ref_ptr<report> const& current,
	                                                     std::error_code& ec,
	                                                     git_diff_find_options const* opts,
	                                                     file_diff::initial initial_policy) const {
		auto const* parent_id = current->parent_id();
		ref_ptr<report> parent{};
		if (parent_id) {
			std::error_code ignore{};
			parent = lookup<report>(*parent_id, ignore);
		}

		if (parent) return diff_betwen_reports(current, parent, ec, opts);

		if (initial_policy == file_diff::initial_with_self) return diff_betwen_reports(current, current, ec);

		auto const files = current->files(*this, ec);
		if (ec) return {};

		std::vector<file_stats> result{};
		for (auto const& entry : files->entries()) {
			auto const path = entry->path();

			result.push_back({
			    .filename = {path.data(), path.size()},
			    .current = entry->stats(),
			    .previous = {},
			    .previous_name = {},
			    .diff_kind = file_diff::added,
			});
		}

		std::stable_sort(result.begin(), result.end(), path_sort_less);
		return result;
	}

#undef PATH_AND_STATS
#undef RENAMED_PREV
#undef NO_PREV
#undef FIND_IN_POOL
}  // namespace cov
