// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <chrono>
#include <cov/format_args.hh>
#include <cov/reference.hh>
#include <cov/report.hh>
#include <cstdio>
#include <map>
#include <memory>
#include <span>
#include <string>
#include <utility>
#include <variant>
#include <vector>

namespace cov {
	struct repository;

	enum translatable {
		in_the_future,
		seconds_ago,
		minutes_ago,
		hours_ago,
		days_ago,
		weeks_ago,
		months_ago,
		years_months_ago,  // uses months_ago
		years_ago,
		mark_failing,
		mark_incomplete,
		mark_passing,
	};
}  // namespace cov

namespace cov::platform {
	bool is_terminal(FILE* out) noexcept;
}

namespace cov::placeholder {
	enum class color {
		normal,
		reset,
		red,
		green,
		yellow,
		blue,
		magenta,
		cyan,
		bold_normal,
		bold_red,
		bold_green,
		bold_yellow,
		bold_blue,
		bold_magenta,
		bold_cyan,
		faint_normal,
		faint_red,
		faint_green,
		faint_yellow,
		faint_blue,
		faint_magenta,
		faint_cyan,
		bg_red,
		bg_green,
		bg_yellow,
		bg_blue,
		bg_magenta,
		bg_cyan,
		rating_lines,
		bold_rating_lines,
		faint_rating_lines,
		bg_rating_lines,
		rating_functions,
		bold_rating_functions,
		faint_rating_functions,
		bg_rating_functions,
		rating_branches,
		bold_rating_branches,
		faint_rating_branches,
		bg_rating_branches,
	};

	struct width {
		unsigned total;
		unsigned indent1;
		unsigned indent2;
		constexpr auto operator<=>(width const&) const noexcept = default;
	};

	// %H and %h: either a digit, for an id at given position inside of the
	// object, or a letter, for an id with given meaning
	struct hash {
		char key{};
		bool abbr{};
		constexpr auto operator<=>(hash const&) const noexcept = default;
	};

	// %L: a name of the id from %H with the same digit
	struct label {
		char digit{};
		constexpr auto operator<=>(label const&) const noexcept = default;
	};

	enum class stats {
		lines,
		lines_percent,
		lines_total,
		lines_visited,
		lines_rating,
		functions_percent,
		functions_total,
		functions_visited,
		functions_rating,
		branches_percent,
		branches_total,
		branches_visited,
		branches_rating,
	};

	enum class name_type {
		ref_names,
		ref_names_unwrapped,
		magic_ref_names,
		magic_ref_names_unwrapped,
		props,
		props_unwrapped,
		magic_props,
		magic_props_unwrapped,
	};

	struct names {
		name_type type{};
		unsigned indent{};
		constexpr auto operator<=>(names const&) const noexcept = default;
	};

	enum class commit {
		subject,
		subject_sanitized,
		body,
		body_raw,
		branch,
	};

	enum class person {
		name,
		email,
		email_local,
		date,
		date_relative,
		date_timestamp,
		date_iso_like,
		date_iso_strict,
		date_short,
	};
	enum class who { author, committer, reporter };
	using person_info = std::pair<who, person>;

	template <typename Variant, typename Append>
	struct extend;
	template <typename... Variant, typename Append>
	struct extend<std::variant<Variant...>, Append> {
		using type = std::variant<Variant..., Append>;
	};

	using common = std::variant<std::string, char, color, width, hash, label, stats, names, commit, person_info>;

	enum class block_type { loop_start, if_start, end };
	using block_token = std::pair<block_type, std::string>;

	using token = extend<common, block_token>::type;

	template <typename Variant>
	struct block_t {
		block_type type{};
		std::string ref{};
		std::vector<Variant> opcodes{};

		bool operator==(block_t const&) const noexcept = default;
	};

	struct printable : extend<common, block_t<printable>>::type {
		using base_type = extend<common, block_t<printable>>::type;
		using base_type::base_type;
	};

	using block = block_t<printable>;

	using iterator = std::back_insert_iterator<std::string>;
	struct internal_environment;

	struct refs {
		std::string HEAD{};
		std::map<std::string, std::string> tags{}, heads{};
		std::string HEAD_ref{};
		bool operator==(refs const&) const noexcept = default;
		iterator format(iterator out,
		                git::oid const* id,
		                bool wrapped,
		                bool magic_colors,
		                unsigned indent,
		                struct context const&,
		                internal_environment&) const;
	};

	struct ratio {
		unsigned num{}, den{};

		bool operator==(ratio const&) const noexcept = default;
		constexpr ratio gcd() const noexcept {
			auto const div = std::gcd(num, den);
			if (!div) return *this;
			return {.num = num / div, .den = den / div};
		}
	};

	struct base_rating {
		ratio incomplete{};
		ratio passing{};
		bool operator==(base_rating const&) const noexcept = default;
	};

	struct rating {
		base_rating lines{};
		base_rating functions{};
		base_rating branches{};
		bool operator==(rating const&) const noexcept = default;
	};

	struct environment {
		sys_seconds now{};
		unsigned hash_length{};
		refs names{};
		rating marks{.lines{.incomplete{75, 100}, .passing{9, 10}},
		             .functions{.incomplete{75, 100}, .passing{9, 10}},
		             .branches{.incomplete{75, 100}, .passing{9, 10}}};
		std::string_view time_zone{};
		std::string_view locale{};
		void* app{};
		std::string (*translate)(long long count, translatable scale, void* app) = {};
		std::string (*colorize)(color, void* app) = {};
		bool decorate{false};
		bool prop_names{true};
		bool add_align_marks{false};

		bool operator==(environment const&) const noexcept = default;
		static environment from(cov::repository const&, color_feature clr, decorate_feature decorate);
		static rating rating_from(cov::repository const&);
	};

	struct git_person {
		std::string_view name{};
		std::string_view email{};
		sys_seconds date{};

		iterator format(iterator out, internal_environment& env, person fld) const;
		static git_person from(cov::commit_info::person const& person) noexcept {
			return {.name = person.name, .email = person.email, .date = person.date};
		}
	};

	struct git_commit_view {
		std::string_view branch{};
		std::string_view message{};
		git_person author{}, committer{};

		iterator format(iterator out, internal_environment& env, commit fld) const;
		iterator format(iterator out, internal_environment& env, person_info const& pair) const {
			if (std::get<0>(pair) == who::author) return author.format(out, env, std::get<1>(pair));
			return committer.format(out, env, std::get<1>(pair));
		}
		static git_commit_view from(cov::commit_info const& commit) noexcept {
			return {
			    .branch = commit.branch(),
			    .message = commit.message(),
			    .author = git_person::from(commit.author()),
			    .committer = git_person::from(commit.committer()),
			};
		}
	};

	struct object_list {
		virtual ~object_list();

		virtual std::unique_ptr<struct object_facade> next() = 0;
	};

	struct object_facade {
		virtual ~object_facade();

		// type of the object
		std::string_view name() const noexcept { return label('1'); }
		// name of the id under this digit; empty, if there is none
		std::string_view label(char digit) const noexcept;
		// nullptr, if this object does not have such id
		git::oid const* id(char digit_or_letter) noexcept;
		// goes before the digits, if this is not an id of an object; it is never
		// abbreviated
		std::string_view id_prefix(char digit_or_letter) const noexcept;
		virtual std::unique_ptr<object_list> loop(std::string_view);
		virtual bool condition(std::string_view tag);
		virtual iterator refs(iterator, bool wrapped, bool magic_colors, unsigned indent, internal_environment&);
		virtual iterator props(iterator, bool wrapped, bool magic_colors, unsigned indent, internal_environment&);
		virtual std::chrono::sys_seconds added() noexcept;
		virtual io::v1::coverage_stats const* stats() noexcept;
		virtual git_commit_view const* git() noexcept;

		static std::unique_ptr<object_facade> present_oid(git::oid_view, cov::repository const&);
		static std::unique_ptr<object_facade> present_report(ref_ptr<cov::report> const&, cov::repository const*);
		static std::unique_ptr<object_facade> present_build(cov::report::build const*, cov::repository const*);
		static std::unique_ptr<object_facade> present_build(ref_ptr<cov::build> const&, cov::repository const*);
		static std::unique_ptr<object_facade> present_files(ref_ptr<cov::files> const&, cov::repository const*);
		static std::unique_ptr<object_facade> present_file(cov::files::entry const*, cov::repository const*);

	protected:
		struct id_name {
			char letter;
			std::string_view label;
		};

		// The ids stored in the object, in the order of digits, starting with
		// the object itself
		virtual std::span<id_name const> stored_ids() const noexcept = 0;
		// Called with letters only; some of them could be missing from stored_ids()
		virtual git::oid const* id_from(char letter) noexcept = 0;
	};

	struct context {
		object_facade* facade{};

		context() = default;
		context(object_facade* facade) : facade{facade} {}

		iterator format(iterator out, internal_environment& env, color fld) const;
		iterator format(iterator out, internal_environment& env, hash const& fld) const;
		iterator format(iterator out, internal_environment& env, label const& fld) const;
		iterator format(iterator out, internal_environment& env, placeholder::stats fld) const;
		iterator format(iterator out, internal_environment& env, placeholder::names const& names) const;
		iterator format(iterator out, internal_environment& env, commit fld) const;
		iterator format(iterator out, internal_environment& env, person_info const& pair) const;
		iterator format_with(iterator out, internal_environment& env, placeholder::printable const& fmt) const;
		iterator format_all(iterator out,
		                    internal_environment& env,
		                    std::vector<placeholder::printable> const& opcodes) const;

		iterator format_properties(iterator out,
		                           internal_environment& env,
		                           bool wrapped,
		                           bool magic_colors,
		                           unsigned indent,
		                           std::map<std::string, cov::report::property> const& properties) const;

	private:
		struct width_cleaner {
			internal_environment& env;
			~width_cleaner() noexcept;
		};
	};

}  // namespace cov::placeholder

namespace cov {
	class formatter {
	public:
		explicit formatter(std::vector<placeholder::printable>&& format);

		static formatter from(std::string_view input);
		static std::string shell_colorize(placeholder::color, void*);

		std::string format(placeholder::context const&, placeholder::environment const&) const;

		std::vector<placeholder::printable> const& parsed() const noexcept { return format_; }

		static translatable apply_mark(io::v1::stats const& stats, placeholder::base_rating const& marks);

		static placeholder::color apply_mark(placeholder::color color,
		                                     io::v1::stats const& stats,
		                                     placeholder::rating const& marks);

		static std::string no_translation(long long count, translatable scale, void*);

	private:
		std::vector<placeholder::printable> format_{};
		bool needs_timezones_{true};
	};
}  // namespace cov
