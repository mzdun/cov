// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/io/commit_info.hh>
#include <string>
#include <string_view>
#include <utility>
#include "text.hh"

namespace cov::io::handlers {
	using namespace std::literals;

	namespace {
		constexpr auto COMMIT = "commit"sv;
		constexpr auto BRANCH = "branch"sv;
		constexpr auto AUTHOR = "author"sv;
		constexpr auto COMMITTER = "committer"sv;
		constexpr auto ENCODING = "encoding"sv;

		constexpr std::string_view keys[] = {COMMIT, BRANCH, AUTHOR, COMMITTER, ENCODING};
	}  // namespace

	ref_ptr<counted> commit_info::load(git::oid_view id, git::bytes payload, std::error_code& ec) const {
		ec = make_error_code(errc::bad_syntax);

		auto const text = std::string_view{reinterpret_cast<char const*>(payload.data()), payload.size()};
		auto const header_end = text.find("\n\n"sv);
		if (header_end == std::string_view::npos) return {};

		auto const values = text::read_keys(payload.subview(0, header_end + 1), keys);
		if (!values) return {};
		auto const& [commit, branch, author, committer, encoding] = *values;
		if (!commit || !author || !committer) return {};
		// nothing to write means there is no key
		if ((branch && branch->empty()) || (encoding && encoding->empty())) return {};

		auto const commit_id = text::parse_oid(*commit, id.type());
		auto const branch_name = text::parse_name(branch.value_or(std::string_view{}));
		if (!commit_id || !branch_name) return {};

		ec.clear();
		return cov::commit_info::from_lines(id, *commit_id, *branch_name, *author, *committer,
		                                    encoding.value_or(std::string_view{}), text.substr(header_end + 2));
	}

	bool commit_info::store(ref_ptr<counted> const& value, std::string& payload) const {
		auto const obj = as_a<cov::commit_info>(static_cast<object const*>(value.get()));
		if (!obj || obj->commit_id().is_zero()) return false;

		for (auto const line : {obj->author_line(), obj->committer_line(), obj->encoding()}) {
			if (line.find('\n') != std::string_view::npos) return false;
		}

		text::put_line(payload, COMMIT, obj->commit_id().str());
		if (!obj->branch().empty()) {
			std::string branch{};
			text::put_name(branch, obj->branch());
			text::put_line(payload, BRANCH, branch);
		}
		text::put_line(payload, AUTHOR, obj->author_line());
		text::put_line(payload, COMMITTER, obj->committer_line());
		if (!obj->encoding().empty()) text::put_line(payload, ENCODING, obj->encoding());
		payload.push_back('\n');
		payload.append(obj->message());
		return true;
	}
}  // namespace cov::io::handlers
