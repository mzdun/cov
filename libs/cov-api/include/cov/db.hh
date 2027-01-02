// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <cov/counted.hh>
#include <cov/git2/oid.hh>
#include <cov/object.hh>
#include <filesystem>
#include <optional>
#include <string>
#include <system_error>
#include <vector>

namespace cov {
	// An object as it is stored, without its header. See io::db_object::split
	// for the objects in the old format
	struct raw_object {
		git::oid id{};
		std::string type{};
		std::vector<std::byte> contents{};
	};

	struct backend : public counted {
		template <typename Object>
		ref_ptr<Object> lookup(git::oid_view id) {
			return as_a<Object>(lookup_object(id));
		}
		template <typename Object>
		ref_ptr<Object> lookup(git::oid_view id, size_t character_count) {
			return as_a<Object>(lookup_object(id, character_count));
		}
		virtual bool write(git::oid&, ref_ptr<object> const&) = 0;
		// The id this object would get from write(), but nothing is written
		virtual bool calc_id(git::oid&, ref_ptr<object> const&) const = 0;

		// Nothing is decoded, so this works for the objects of unknown types.
		// If there is no such object, it is git::errc::notfound
		virtual std::optional<raw_object> load_raw(git::oid_view id,
		                                           size_t character_count,
		                                           std::error_code& ec) const = 0;

		static ref_ptr<backend> loose_backend(std::filesystem::path const&, git_oid_t type = GIT_OID_SHA1);

	private:
		friend struct repository;
		virtual ref_ptr<object> lookup_object(git::oid_view id) const = 0;
		virtual ref_ptr<object> lookup_object(git::oid_view id, size_t character_count) const = 0;
	};
}  // namespace cov
