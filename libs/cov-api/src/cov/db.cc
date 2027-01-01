// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <fmt/format.h>
#include <git2/oid.h>
#include <cov/db.hh>
#include <cov/git2/error.hh>
#include <cov/hash/sha1.hh>
#include <cov/io/build.hh>
#include <cov/io/commit_info.hh>
#include <cov/io/coverage.hh>
#include <cov/io/db_object.hh>
#include <cov/io/file.hh>
#include <cov/io/files.hh>
#include <cov/io/functions.hh>
#include <cov/io/lines.hh>
#include <cov/io/report.hh>
#include <cov/io/safe_stream.hh>
#include <cov/io/v1/build.hh>
#include <cov/io/v1/files.hh>
#include <cov/io/v1/function_coverage.hh>
#include <cov/io/v1/line_coverage.hh>
#include <cov/io/v1/report.hh>
#include <cov/zstream.hh>
#include <cstdio>
#include <optional>
#include <string>
#include <utility>
#include <vector>
#include "path-utils.hh"

namespace cov {
	namespace {
		using namespace ::std::literals;

		bool load_zstream(std::filesystem::path const& filename, std::vector<std::byte>& output) {
			auto const file = io::fopen(filename, "rb");
			if (!file) return false;
			auto const bytes = file.read();
			buffer_zstream z{zstream::inflate};
			if (z.append({bytes.data(), bytes.size()}) != bytes.size()) return false;

			output = z.close().data;
			return true;
		}

		struct digest_stream final : write_stream {
			hash::sha1 digest{};

			// required by the interface, but there is nothing to open
			bool opened() const noexcept override { return true; }  // GCOV_EXCL_LINE
			size_t write(git::bytes data) override {
				digest.update(data);
				return data.size();
			}
		};
	}  // namespace

	class loose_backend : public counted_impl<backend> {
	public:
		loose_backend(std::filesystem::path const&);
		ref_ptr<object> lookup_object(git::oid_view id) const override;
		ref_ptr<object> lookup_object(git::oid_view id, size_t character_count) const override;
		bool write(git::oid& id, ref_ptr<object> const& obj) override;
		bool calc_id(git::oid& id, ref_ptr<object> const& obj) const override;
		std::optional<raw_object> load_raw(git::oid_view id,
		                                   size_t character_count,
		                                   std::error_code& ec) const override;

	private:
		// The entire id, only if it is not ambiguous
		std::optional<git::oid> expand(git::oid_view id, size_t character_count) const;

		std::filesystem::path root_{};
		io::db_object io_{};
	};

	loose_backend::loose_backend(std::filesystem::path const& root) : root_{root} {
		io_.add_handler<io::handlers::report>("report"sv);
		io_.add_handler<io::handlers::build>("build"sv);
		io_.add_handler<io::handlers::commit_info>("git"sv);
		io_.add_handler<io::handlers::files>("files"sv);
		io_.add_handler<io::handlers::coverage>("coverage"sv);
		io_.add_handler<io::handlers::lines>("lines"sv);
		io_.add_handler<io::handlers::functions>("functions"sv);

		auto& v1 = io_.v1();
		v1.add_handler<io::v1::OBJECT::REPORT, io::v1::handlers::report>();
		v1.add_handler<io::v1::OBJECT::BUILD, io::v1::handlers::build>();
		v1.add_handler<io::v1::OBJECT::FILES, io::v1::handlers::files>();
		v1.add_handler<io::v1::OBJECT::COVERAGE, io::v1::handlers::line_coverage>();
		v1.add_handler<io::v1::OBJECT::FUNCTIONS, io::v1::handlers::function_coverage>();
	}

	ref_ptr<object> loose_backend::lookup_object(git::oid_view id) const {
		std::vector<std::byte> bytes;
		if (!load_zstream(root_ / id.path(), bytes)) return {};

		std::error_code ec{};
		auto result = io_.load(id, {bytes.data(), bytes.size()}, ec);
		if (!result || ec || !result->is_object()) return {};

		return ref_ptr{take(static_cast<cov::object*>(result.unlink()))};
	}

	std::optional<git::oid> loose_backend::expand(git::oid_view id, size_t character_count) const {
		if (character_count >= GIT_OID_SHA1_HEXSIZE) return id.oid();

		if (character_count < GIT_OID_MINPREFIXLEN) return std::nullopt;
		static_assert(GIT_OID_MINPREFIXLEN > 2);

		char buffer[GIT_OID_SHA1_HEXSIZE];
		if (git_oid_fmt(buffer, id.ref)) return std::nullopt;
		auto view = std::string_view{buffer, character_count};
		auto dir = view.substr(0, 2);
		auto match = view.substr(2);

		std::error_code ec{};
		auto it = std::filesystem::directory_iterator{root_ / dir, ec};
		if (ec) return std::nullopt;

		std::optional<git::oid> result{};
		for (auto const& entry : it) {
			auto filename = get_path(entry.path().filename());
			if (!filename.starts_with(match)) continue;
			if (result) return std::nullopt;
			result = git::oid::from(fmt::format("{}{}", dir, filename));
		}
		return result;
	}

	ref_ptr<object> loose_backend::lookup_object(git::oid_view id, size_t character_count) const {
		auto const full_id = expand(id, character_count);
		if (!full_id) return {};
		return lookup_object(*full_id);
	}

	std::optional<raw_object> loose_backend::load_raw(git::oid_view id,
	                                                  size_t character_count,
	                                                  std::error_code& ec) const {
		auto const full_id = expand(id, character_count);
		auto const path = full_id ? root_ / full_id->path() : std::filesystem::path{};
		std::error_code ignore{};
		if (!full_id || !std::filesystem::exists(path, ignore)) {
			ec = git::make_error_code(git::errc::notfound);
			return std::nullopt;
		}

		std::vector<std::byte> bytes;
		if (!load_zstream(path, bytes)) {
			ec = io::make_error_code(io::errc::bad_syntax);
			return std::nullopt;
		}

		auto const view = io::db_object::split({bytes.data(), bytes.size()}, ec);
		if (!view) return std::nullopt;

		return raw_object{
		    .id = *full_id, .type = std::string{view->type}, .contents = {view->payload.begin(), view->payload.end()}};
	}

	bool loose_backend::write(git::oid& id, ref_ptr<object> const& obj) {
		io::safe_z_stream output{root_, "object"sv};
		if (!output.opened()) return false;

		if (!io_.store(obj, output)) {
			output.rollback();
			return false;
		}

		id = output.finish();
		return true;
	}

	bool loose_backend::calc_id(git::oid& id, ref_ptr<object> const& obj) const {
		digest_stream output{};
		if (!io_.store(obj, output)) return false;
		auto const digest = output.digest.finalize();
		return !git_oid_from_raw(&id.id, reinterpret_cast<unsigned char const*>(digest.data), GIT_OID_SHA1);
	}

	ref_ptr<backend> backend::loose_backend(std::filesystem::path const& root) {
		return make_ref<cov::loose_backend>(root);
	}
}  // namespace cov
