// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <git2/commit.h>
#include <charconv>
#include <cov/encoding.hh>
#include <cov/git2/commit.hh>
#include <cov/report.hh>
#include <string>
#include <string_view>
#include <utility>

namespace cov {
	using namespace std::literals;

	namespace {
		std::string S(std::string_view value) { return {value.data(), value.size()}; }

		std::string_view strip(std::string_view text) {
			static constexpr auto spaces = " \t\r\n\v\f"sv;
			auto const first = text.find_first_not_of(spaces);
			if (first == std::string_view::npos) return {};
			return text.substr(first, text.find_last_not_of(spaces) - first + 1);
		}

		struct person_impl {
			std::string name{};
			std::string email{};
			sys_seconds date{};
			std::chrono::minutes utc_offset{};

			static person_impl from(cov::commit_info::person const& value) {
				return {
				    .name = S(value.name),
				    .email = S(value.email),
				    .date = value.date,
				    .utc_offset = value.utc_offset,
				};
			}

			// The line is a copy from a commit and can have anything inside;
			// whatever cannot be read is left empty
			static person_impl from_line(std::string_view line) {
				person_impl result{};

				auto const open = line.find('<');
				result.name = S(strip(line.substr(0, open)));
				if (open == std::string_view::npos) return result;

				line = line.substr(open + 1);
				result.email = S(strip(line.substr(0, line.find('>'))));

				// some names or emails have an additional '>'
				auto const close = line.rfind('>');
				if (close == std::string_view::npos) return result;
				line = strip(line.substr(close + 1));

				auto const space = line.find(' ');
				result.date = date_from(line.substr(0, space));
				if (space != std::string_view::npos) result.utc_offset = offset_from(strip(line.substr(space + 1)));
				return result;
			}

			std::string line() const {
				auto const offset = utc_offset.count();
				auto const minutes = offset < 0 ? -offset : offset;
				return fmt::format("{} <{}> {} {}{:02}{:02}", name, email, date.time_since_epoch().count(),
				                   offset < 0 ? '-' : '+', minutes / 60, minutes % 60);
			}

			cov::commit_info::person view() const noexcept {
				return {.name = name, .email = email, .date = date, .utc_offset = utc_offset};
			}

		private:
			template <typename Int>
			static bool number_from(std::string_view text, Int& result) {
				auto const end = text.data() + text.size();
				auto const [ptr, err] = std::from_chars(text.data(), end, result);
				return ptr == end && err == std::errc{};
			}

			static sys_seconds date_from(std::string_view text) {
				std::int64_t result{};
				return number_from(text, result) ? sys_seconds{std::chrono::seconds{result}} : sys_seconds{};
			}

			static std::chrono::minutes offset_from(std::string_view text) {
				unsigned hhmm{};
				if (text.size() != 5 || (text.front() != '+' && text.front() != '-') ||
				    !number_from(text.substr(1), hhmm))
					return {};
				auto const result = std::chrono::minutes{hhmm / 100 * 60 + hhmm % 100};
				return text.front() == '-' ? -result : result;
			}
		};

		struct impl : counted_impl<cov::commit_info> {
			struct data {
				git::oid oid{};
				git::oid commit{};
				std::string branch{};
				person_impl author{};
				person_impl committer{};
				std::string author_line{};
				std::string committer_line{};
				std::string encoding{};
				std::string message{};
			};

			explicit impl(data&& values) : data_{std::move(values)} {}

			git::oid const* oid() const noexcept override { return data_.oid.is_zero() ? nullptr : &data_.oid; }
			git::oid const& commit_id() const noexcept override { return data_.commit; }
			std::string_view branch() const noexcept override { return data_.branch; }
			cov::commit_info::person author() const noexcept override { return data_.author.view(); }
			cov::commit_info::person committer() const noexcept override { return data_.committer.view(); }
			std::string_view encoding() const noexcept override { return data_.encoding; }
			std::string_view message() const noexcept override { return data_.message; }
			std::string_view author_line() const noexcept override { return data_.author_line; }
			std::string_view committer_line() const noexcept override { return data_.committer_line; }

		private:
			data data_{};
		};

		// The rest of the first line starting with the key
		std::string_view header_value(std::string_view header, std::string_view key) {
			while (!header.empty()) {
				auto const end = header.find('\n');
				auto const line = header.substr(0, end);
				if (line.starts_with(key) && line.substr(key.size()).starts_with(' '))
					return line.substr(key.size() + 1);
				if (end == std::string_view::npos) break;
				header.remove_prefix(end + 1);
			}
			return {};
		}
	}  // namespace

	ref_ptr<commit_info> commit_info::in_utf8(ref_ptr<commit_info> const& commit) {
		if (!commit) return {};

		// The lines are converted before they are parsed, like in git: in some of
		// the encodings, '<' can be a part of another character
		auto const encoding = commit->encoding();
		auto const author = to_utf8(commit->author_line(), encoding);
		auto const committer = to_utf8(commit->committer_line(), encoding);
		auto const message = to_utf8(commit->message(), encoding);
		if (author == commit->author_line() && committer == commit->committer_line() && message == commit->message())
			return commit;

		auto const* oid = commit->oid();
		return from_lines(oid ? *oid : git::oid{}, commit->commit_id(), commit->branch(), author, committer, {},
		                  message);
	}

	ref_ptr<commit_info> commit_info::create(git::oid_view commit,
	                                         std::string_view branch,
	                                         person const& author,
	                                         person const& committer,
	                                         std::string_view encoding,
	                                         std::string_view message) {
		auto author_data = person_impl::from(author);
		auto committer_data = person_impl::from(committer);
		auto author_line = author_data.line();
		auto committer_line = committer_data.line();
		return make_ref<impl>(impl::data{
		    .commit = commit.oid(),
		    .branch = S(branch),
		    .author = std::move(author_data),
		    .committer = std::move(committer_data),
		    .author_line = std::move(author_line),
		    .committer_line = std::move(committer_line),
		    .encoding = S(encoding),
		    .message = S(message),
		});
	}

	ref_ptr<commit_info> commit_info::from_lines(git::oid_view oid,
	                                             git::oid_view commit,
	                                             std::string_view branch,
	                                             std::string_view author_line,
	                                             std::string_view committer_line,
	                                             std::string_view encoding,
	                                             std::string_view message) {
		return make_ref<impl>(impl::data{
		    .oid = oid.oid(),
		    .commit = commit.oid(),
		    .branch = S(branch),
		    .author = person_impl::from_line(author_line),
		    .committer = person_impl::from_line(committer_line),
		    .author_line = S(author_line),
		    .committer_line = S(committer_line),
		    .encoding = S(encoding),
		    .message = S(message),
		});
	}

	ref_ptr<commit_info> commit_info::from(git::commit const& commit, std::string_view branch) {
		// git_commit_author() and git_commit_committer() trim the names
		auto const header = std::string_view{git_commit_raw_header(commit.raw())};
		return from_lines(git::oid{}, commit.oid(), branch, header_value(header, "author"sv),
		                  header_value(header, "committer"sv), header_value(header, "encoding"sv),
		                  commit.message_raw());
	}
}  // namespace cov
