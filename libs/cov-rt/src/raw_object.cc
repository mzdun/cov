// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <git2/sys/errors.h>
#include <cov/app/raw_object.hh>
#include <cov/git2/error.hh>
#include <cov/revparse.hh>
#include <cstdio>

#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace cov::app {
	namespace {
#ifdef _WIN32
		class binary_mode {
		public:
			explicit binary_mode(FILE* out) : out_{out} {
				std::fflush(out_);
				previous_ = _setmode(_fileno(out_), _O_BINARY);
			}
			~binary_mode() {
				std::fflush(out_);
				if (previous_ != -1) _setmode(_fileno(out_), previous_);
			}
			binary_mode(binary_mode const&) = delete;
			binary_mode& operator=(binary_mode const&) = delete;

		private:
			FILE* out_;
			int previous_;
		};
#endif
	}  // namespace

	std::optional<raw_object> find_raw_object(cov::repository const& repo, std::string_view name, std::error_code& ec) {
		git::oid id{};
		size_t length = GIT_OID_SHA1_HEXSIZE;

		ec = revs::parse_single(repo, name, id);
		if (ec == git::errc::notfound) {
			// The revisions need an object, which can be decoded, and know
			// nothing about the blobs
			if (name.size() <= length && !git_oid_from_prefix(&id.id, name.data(), name.size(), GIT_OID_SHA1)) {
				length = name.size();
				ec.clear();
			}
		} else if (!ec && id.is_zero()) {
			// "HEAD~10" in a shorter history
			ec = git::make_error_code(git::errc::notfound);
		}

		std::optional<raw_object> result{};
		if (!ec) result = repo.load_raw(id, length, ec);
		// what is left there is about the last database looked at
		if (ec == git::errc::notfound) git_error_clear();
		return result;
	}

	bool write_raw_object(raw_object const& object, FILE* out) {
#ifdef _WIN32
		binary_mode const binary{out};
#endif
		auto const& contents = object.contents;
		auto const written = std::fwrite(contents.data(), 1, contents.size(), out);
		return written == contents.size() && !std::fflush(out);
	}
}  // namespace cov::app
