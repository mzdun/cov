// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <cov/git2/odb.hh>
#include <string>

namespace git {
	namespace {
		using namespace std::filesystem;
#ifdef __cpp_lib_char8_t
		std::string get_path(path p) {
			auto const s8 = p.make_preferred().u8string();
			return {reinterpret_cast<char const*>(s8.data()), s8.length()};
		}
#else
		std::string get_path(path p) { return p.make_preferred().u8string(); }
#endif
	}  // namespace

	odb odb::create(std::error_code& ec) { return create_handle<odb>(ec, git_odb_new); }

	odb odb::open(std::filesystem::path const& path, std::error_code& ec, git_oid_t type) {
		git_odb_options const options{.version = GIT_ODB_OPTIONS_VERSION, .oid_type = type};
		return create_handle<odb>(ec, git_odb_open_ext, get_path(path).c_str(), &options);
	}

	void odb::hash(git::oid& out, bytes const& data, git_object_t type, git_oid_t oid_type) noexcept {
		git_object_id_options const options{
		    .version = GIT_OBJECT_ID_OPTIONS_VERSION,
		    .object_type = type,
		    .oid_type = oid_type,
		    .filters = nullptr,
		};
		git_object_id_from_buffer(&out.id, data.data(), data.size(), &options);
	}

	bool odb::exists(git::oid_view id) const noexcept { return !!git_odb_exists(get(), id.ref); }

	std::error_code odb::write(git::oid& out, bytes const& data, git_object_t type) const noexcept {
		return as_error(git_odb_write(&out.id, get(), data.data(), data.size(), type));
	}
}  // namespace git
