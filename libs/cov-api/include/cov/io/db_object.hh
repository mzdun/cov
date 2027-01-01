// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <concepts>
#include <cov/git2/bytes.hh>
#include <cov/git2/oid.hh>
#include <cov/io/error.hh>
#include <cov/io/v1/db_object.hh>
#include <cov/object.hh>
#include <cov/streams.hh>
#include <functional>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

namespace cov::io {
	// Reads and writes the payload of a single type of objects; the header,
	// with the type and the size, belongs to the db_object.
	struct db_handler {
		virtual ~db_handler();

		virtual ref_ptr<counted> load(git::oid_view id, git::bytes payload, std::error_code& ec) const = 0;
		virtual bool recognized(ref_ptr<counted> const& obj) const = 0;
		// Appends to the payload; nothing is written, if this returns false
		virtual bool store(ref_ptr<counted> const& obj, std::string& payload) const = 0;
	};

	template <typename Handled>
	struct db_handler_for : db_handler {
		bool recognized(ref_ptr<counted> const& obj) const override {
			if (!obj || !obj->is_object()) return false;
			return is_a<Handled>(static_cast<object const*>(obj.get()));
		}
	};

	// Objects starting with "{type} {size}\0". The v1 objects can still be
	// read, but they are never written.
	class db_object {
	public:
		struct raw_view {
			std::string_view type{};
			git::bytes payload{};
		};

		// Takes off the header, but does not look inside of the payload. The v1
		// objects have no such header: the type is the magic value and the
		// payload is the entire object
		static std::optional<raw_view> split(git::bytes data, std::error_code& ec);

		template <std::derived_from<db_handler> Handler>
		void add_handler(std::string_view type) {
			return add_handler(type, std::make_unique<Handler>());
		}
		void add_handler(std::string_view type, std::unique_ptr<db_handler>&& handler);
		void remove_handler(std::string_view type);

		v1::db_object& v1() noexcept { return v1_; }

		// The data is an entire object, with its header
		ref_ptr<counted> load(git::oid_view id, git::bytes data, std::error_code& ec) const;
		bool store(ref_ptr<counted> const& value, write_stream& out) const;

	private:
		std::map<std::string, std::unique_ptr<db_handler>, std::less<>> handlers_{};
		v1::db_object v1_{};
	};
}  // namespace cov::io
