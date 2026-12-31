// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <charconv>
#include <cov/git2/blob.hh>
#include <cov/io/report.hh>
#include <cov/io/strings.hh>
#include <cov/io/types.hh>
#include <cov/memory.hh>
#include <cov/repository.hh>
#include <json/json.hpp>
#include <limits>
#include <map>
#include <string>
#include <utility>
#include <vector>

namespace cov::io::handlers {
	namespace {
		std::string S(std::string_view value) { return {value.data(), value.size()}; }

		struct person {
			std::string name;
			std::string email;
			sys_seconds date;
			std::chrono::minutes utc_offset;

			static person from(cov::commit_info::person const& value) {
				return {
				    .name = S(value.name),
				    .email = S(value.email),
				    .date = value.date,
				    .utc_offset = value.utc_offset,
				};
			}

			cov::commit_info::person view() const noexcept {
				return {.name = name, .email = email, .date = date, .utc_offset = utc_offset};
			}
		};

		struct commit_impl : counted_impl<cov::commit_info> {
			commit_impl(git::oid_view commit,
			            std::string_view branch,
			            cov::commit_info::person const& author,
			            cov::commit_info::person const& committer,
			            std::string_view encoding,
			            std::string_view message)
			    : commit_{commit.oid()}
			    , branch_{S(branch)}
			    , author_{handlers::person::from(author)}
			    , committer_{handlers::person::from(committer)}
			    , encoding_{S(encoding)}
			    , message_{S(message)} {}

			git::oid const* oid() const noexcept override { return nullptr; }
			git::oid const& commit_id() const noexcept override { return commit_; }
			std::string_view branch() const noexcept override { return branch_; }
			cov::commit_info::person author() const noexcept override { return author_.view(); }
			cov::commit_info::person committer() const noexcept override { return committer_.view(); }
			std::string_view encoding() const noexcept override { return encoding_; }
			std::string_view message() const noexcept override { return message_; }

		private:
			git::oid commit_{};
			std::string branch_{};
			handlers::person author_{};
			handlers::person committer_{};
			std::string encoding_{};
			std::string message_{};
		};

		struct build_impl : cov::report::build {
			build_impl(git::oid_view build_id,
			           git::oid_view files_id,
			           std::string_view props,
			           io::v1::coverage_stats const& stats)
			    : build_id_{build_id.oid()}
			    , files_id_{files_id.oid()}
			    , props_{cov::report::builder::normalize(props)}
			    , stats_{stats} {}

			~build_impl() = default;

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

		struct impl : counted_impl<cov::report> {
			explicit impl(git::oid_view oid,
			              git::oid_view parent,
			              git::oid_view file_list,
			              ref_ptr<commit_info> const& commit,
			              sys_seconds add_time_utc,
			              io::v1::coverage_stats const& stats,
			              std::vector<std::unique_ptr<build>>&& builds)
			    : oid_{oid.oid()}
			    , parent_{parent.oid()}
			    , file_list_{file_list.oid()}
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
				return repo.lookup<cov::files>(files_id ? *files_id : file_list_, ec);
			}
			sys_seconds add_time_utc() const noexcept override { return add_time_utc_; }
			io::v1::coverage_stats const& stats() const noexcept override { return stats_; }
			std::span<std::unique_ptr<build> const> entries() const noexcept override { return builds_; }

		private:
			git::oid oid_{};
			git::oid parent_{};
			git::oid file_list_{};  // only from v1, when there is no single build to ask
			ref_ptr<commit_info> commit_{};
			sys_seconds add_time_utc_{};
			io::v1::coverage_stats stats_{};
			std::vector<std::unique_ptr<build>> builds_{};
		};

		constexpr uint32_t uint_32(size_t value) {
			return static_cast<uint32_t>(value & std::numeric_limits<uint32_t>::max());
		}
		static_assert(sizeof(1ull) > 4);
		static_assert(uint_32(std::numeric_limits<size_t>::max()) == 0xFFFF'FFFF);

		bool load_resources(std::vector<std::unique_ptr<cov::report::build>>& builds,
		                    read_stream& in,
		                    strings_view_base const& strings,
		                    git::oid_view file_list,
		                    uint32_t entry_size,
		                    uint32_t entry_count) {
			std::vector<std::byte> buffer{};
			builds.reserve(entry_count);

			// v1 entries do not have the list of files, but a single build has the same list as its report
			auto const files_id = entry_count == 1 ? file_list.oid() : git::oid{};

			for (uint32_t index = 0; index < entry_count; ++index) {
				if (!in.load(buffer, entry_size)) return {};
				auto const& entry = *reinterpret_cast<v1::report::entry const*>(buffer.data());

				if (!strings.is_valid(entry.propset)) return false;

				builds.push_back(
				    mk_unique<build_impl>(entry.build.sha1(), files_id, strings.at(entry.propset), entry.stats));
			}

			return true;
		}
	}  // namespace

	ref_ptr<counted> report::load(uint32_t, uint32_t, git::oid_view id, read_stream& in, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);
		v1::report header{};
		if (!in.load(header)) {
			return {};
		}

		if (!io::header_valid(header)) {
			return {};
		}

		if (!in.skip((header.strings.offset * sizeof(uint32_t)) - sizeof(header))) {
			return {};
		}
		strings_view strings{};
		if (!strings.load_from(in, header.strings)) {
			return {};
		}

		if (!strings.is_valid(header.git.branch) || !strings.is_valid(header.git.author.name) ||
		    !strings.is_valid(header.git.author.email) || !strings.is_valid(header.git.committer.name) ||
		    !strings.is_valid(header.git.committer.email) || !strings.is_valid(header.git.message)) {
			return {};
		}

		auto const at = [&](io::str offset) { return strings.at(offset); };

		auto branch = at(header.git.branch), author_name = at(header.git.author.name),
		     author_email = at(header.git.author.email), committer_name = at(header.git.committer.name),
		     committer_email = at(header.git.committer.email), message = at(header.git.message);

		if (!in.skip((header.entries.offset - (header.strings.offset + header.strings.size)) * sizeof(uint32_t))) {
			return {};
		}

		std::vector<std::unique_ptr<cov::report::build>> builds{};
		if (!load_resources(builds, in, strings, header.file_list.sha1(),
		                    static_cast<uint32_t>(header.entries.size * sizeof(uint32_t)), header.entries.count)) {
			return {};
		}

		ec.clear();
		// v1 has only one date and no time zones
		auto const committed = header.git.committed.to_seconds();
		auto const commit = commit_info::create(
		    header.git.commit_id.sha1(), branch, {.name = author_name, .email = author_email, .date = committed},
		    {.name = committer_name, .email = committer_email, .date = committed}, {}, message);
		return make_ref<impl>(id, header.parent.sha1(), header.file_list.sha1(), commit, header.added.to_seconds(),
		                      header.stats, std::move(builds));
	}

	bool report::store(ref_ptr<counted> const& value, write_stream& out) const {
		auto const obj = as_a<cov::report>(static_cast<object const*>(value.get()));
		if (!obj) return false;

		// The commit_info inside of a v1 report does not need any repository
		std::error_code ec{};
		auto const commit = obj->git(repository{}, ec);
		if (!commit || ec) return false;
		auto const author = commit->author();
		auto const committer = commit->committer();

		auto stg = [&] {
			strings_builder strings{};
			strings.insert(commit->branch());
			strings.insert(author.name);
			strings.insert(author.email);
			strings.insert(committer.name);
			strings.insert(committer.email);
			strings.insert(commit->message());

			for (auto const& entry : obj->entries()) {
				strings.insert(entry->props_json());
			}

			return strings.build();
		}();

		auto const locate = [&, size = stg.size()](std::string_view value) {
			auto const offset = stg.locate_or(value, size + 1);
			auto const offset32 = uint_32(offset);
			if (offset != offset32) throw false;
			return static_cast<io::str>(offset32);
		};

		auto const time_stamp = [](sys_seconds time) {
			timestamp ts{};
			ts = time;
			return ts;
		};

		auto const id_or_zero = [](git::oid const* id) { return id ? id->id : git::oid{}.id; };

		auto const* build = obj->single_build();

		v1::report report{
		    .strings = stg.after<v1::report>(),
		    .parent = id_or_zero(obj->parent_id()),
		    .file_list = id_or_zero(build ? build->files_id() : nullptr),
		    .entries = stg.align_array<v1::report, v1::report::entry>(obj->entries().size()),
		    .added = time_stamp(obj->add_time_utc()),
		    .git = {.branch = locate(commit->branch()),
		            .author = {.name = locate(author.name), .email = locate(author.email)},
		            .committer = {.name = locate(committer.name), .email = locate(committer.email)},
		            .message = locate(commit->message()),
		            .commit_id = commit->commit_id().id,
		            .committed = time_stamp(committer.date)},
		    .stats = obj->stats(),
		};

		if (!out.store(report)) return false;
		if (!out.store({stg.data(), stg.size()})) return false;

		for (auto const& entry : obj->entries()) {
			auto& in = *entry;

			if (!out.store(v1::report::entry{
			        .build = in.build_id().id,
			        .propset = locate(in.props_json()),
			        .stats = in.stats(),
			    }))
				return false;
		}

		return true;
	}
}  // namespace cov::io::handlers

namespace cov {
	namespace {
		std::string_view strip(std::string_view str) {
			while (!str.empty() && std::isspace(static_cast<unsigned char>(str.front())))
				str = str.substr(1);
			while (!str.empty() && std::isspace(static_cast<unsigned char>(str.back())))
				str = str.substr(0, str.size() - 1);
			return str;
		}

		json::string to_u8s(std::string_view view) {
			return {reinterpret_cast<char8_t const*>(view.data()), view.size()};
		}

		std::string from_u8s(std::u8string_view view) {
			return {reinterpret_cast<char const*>(view.data()), view.size()};
		}

		json::node node(std::string_view value) {
			if (value.empty()) return json::string{};
			if (value.front() == '\'') {
				value = value.substr(1);
				if (!value.empty() && value.back() == '\'') value = value.substr(0, value.size() - 1);
				return to_u8s(value);
			}
			if (value.front() == '"') {
				value = value.substr(1);
				if (!value.empty() && value.back() == '"') value = value.substr(0, value.size() - 1);
				return to_u8s(value);
			}
			if (value == "true"sv || value == "on"sv) return true;
			if (value == "false"sv || value == "off"sv) return false;

			long long result{};
			auto const begin = value.data();
			auto const end = begin + value.size();
			auto const [ptr, err] = std::from_chars(begin, end, result);
			if (ptr == end && err == std::errc{}) return result;

			return to_u8s(value);
		}

		std::string escape_dict(json::node const& data) {
			if (!std::holds_alternative<json::map>(data)) return {};
			json::string result;
			json::write_json(result, data, json::concise);
			auto view = std::basic_string_view{result};
			if (!view.empty() && view.front() == u8'{') {
				view = view.substr(1, view.size() - 2);
			}
			return from_u8s(view);
		}
	}  // namespace

	ref_ptr<commit_info> commit_info::create(git::oid_view commit,
	                                         std::string_view branch,
	                                         person const& author,
	                                         person const& committer,
	                                         std::string_view encoding,
	                                         std::string_view message) {
		return make_ref<io::handlers::commit_impl>(commit, branch, author, committer, encoding, message);
	}

	report::build::~build() {}

	ref_ptr<report> report::create(git::oid_view oid,
	                               git::oid_view parent,
	                               ref_ptr<commit_info> const& commit,
	                               sys_seconds add_time_utc,
	                               io::v1::coverage_stats const& stats,
	                               std::vector<std::unique_ptr<build>>&& builds) {
		return make_ref<io::handlers::impl>(oid, parent, git::oid{}, commit, add_time_utc, stats, std::move(builds));
	}

	report::builder& report::builder::add(std::unique_ptr<build>&& entry) {
		auto props = normalize(entry->props_json());
		entries_[std::move(props)] = std::move(entry);
		return *this;
	}

	report::builder& report::builder::add(git::oid_view build_id,
	                                      git::oid_view files_id,
	                                      std::string_view props,
	                                      io::v1::coverage_stats stats) {
		return add(mk_unique<io::handlers::build_impl>(build_id, files_id, props, stats));
	}

	bool report::builder::remove(std::string_view props_json) {
		auto const props = normalize(props_json);
		auto it = entries_.find(props);
		if (it == entries_.end()) return false;
		entries_.erase(it);
		return true;
	}

	std::vector<std::unique_ptr<report::build>> report::builder::release() {
		std::vector<std::unique_ptr<report::build>> entries{};
		entries.reserve(entries_.size());
		std::transform(std::move_iterator(entries_.begin()), std::move_iterator(entries_.end()),
		               std::back_inserter(entries), [](auto&& pair) { return std::move(pair.second); });
		entries_.clear();
		return entries;
	}

	std::string report::builder::properties(std::span<std::string const> const& propset) {
		json::map result{};
		for (auto const& prop : propset) {
			auto const property = strip(prop);
			auto const pos = property.find('=');
			if (pos == std::string_view::npos) {
				result.set(to_u8s(property), json::string{});
				continue;
			}
			auto const name = strip(property.substr(0, pos));
			auto const value = strip(property.substr(pos + 1));
			result.set(to_u8s(name), node(value));
		}
		return escape_dict(result);
	}

	std::string report::builder::normalize(std::string_view props) {
		props = strip(props);
		if (props.empty()) return {};

		std::string text{};
		if (props.front() != '{') {
			text.reserve(props.size() + 2);
			text.push_back('{');
			text.append(props);
			text.push_back('}');
			props = text;
		}

		auto const node = json::read_json(to_u8s(props));
		return escape_dict(node);
	}

	std::map<std::string, report::property> report::build::properties(std::string_view props) {
		std::map<std::string, property> result{};

		if (props.empty()) return result;

		std::string text{};
		if (props.front() != '{') {
			text.reserve(props.size() + 2);
			text.push_back('{');
			text.append(props);
			text.push_back('}');
			props = text;
		}

		auto const node = json::read_json(to_u8s(props));
		auto const map = json::cast<json::map>(node);
		if (!map) return {};

		for (auto const& [key, value] : map->items()) {
			if (auto const str = json::cast<json::string>(value); str) {
				result[from_u8s(key)] = from_u8s(*str);
			} else if (auto const b = json::cast<bool>(value); b) {
				result[from_u8s(key)] = *b;
			} else if (auto const num = json::cast<long long>(value); num) {
				result[from_u8s(key)] = *num;
			}
		}
		return result;
	}
}  // namespace cov
