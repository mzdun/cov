// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <concepts>
#include <cov/git2/bytes.hh>
#include <cov/git2/oid.hh>
#include <cov/io/error.hh>
#include <cov/io/types.hh>
#include <cov/object.hh>
#include <cov/streams.hh>
#include <memory>
#include <unordered_map>
#include <utility>

namespace cov::io::v1 {
	struct db_handler {
		virtual ~db_handler();

		virtual ref_ptr<counted> load(uint32_t magic,
		                              uint32_t version,
		                              git::oid_view id,
		                              read_stream& in,
		                              std::error_code& ec) const = 0;
		virtual bool recognized(ref_ptr<counted> const& obj) const = 0;
		virtual bool store(ref_ptr<counted> const& obj, write_stream& in) const = 0;
	};

	template <typename Handled>
	struct db_handler_for : db_handler {
		bool recognized(ref_ptr<counted> const& obj) const override {
			if (!obj || !obj->is_object()) return false;
			return is_a<Handled>(static_cast<object const*>(obj.get()));
		}
	};

	struct OBJECT_or_uint {
		uint32_t value{};
		constexpr OBJECT_or_uint() = default;
		constexpr OBJECT_or_uint(OBJECT value) : value{static_cast<uint32_t>(value)} {}
		constexpr OBJECT_or_uint(uint32_t value) : value{value} {}
	};

	template <OBJECT_or_uint>
	struct version_from_t : std::integral_constant<uint32_t, VERSION> {};

	template <OBJECT_or_uint TAG>
	constexpr auto version_from = version_from_t<TAG>::value;

	class db_object {
	public:
		db_object() = default;

		template <uint32_t magic, std::derived_from<db_handler> Handler>
		void add_handler() {
			return add_handler(magic, std::make_unique<Handler>(), version_from<magic>);
		}
		template <OBJECT magic, std::derived_from<db_handler> Handler>
		void add_handler() {
			return add_handler(magic, std::make_unique<Handler>(), version_from<magic>);
		}
		void add_handler(uint32_t magic, std::unique_ptr<db_handler>&& handler, uint32_t version = VERSION);
		void add_handler(OBJECT magic, std::unique_ptr<db_handler>&& handler, uint32_t version = VERSION) {
			return add_handler(static_cast<uint32_t>(magic), std::move(handler), version);
		}
		void remove_handler(uint32_t magic);
		void remove_handler(OBJECT magic) { return remove_handler(static_cast<uint32_t>(magic)); }

		// Looks only for the magic value of any of the v1 objects
		static bool is_v1(git::bytes data) noexcept;

		ref_ptr<counted> load(git::oid_view id, read_stream& in, std::error_code& ec) const;
		bool store(ref_ptr<counted> const& value, write_stream& in) const;

	private:
		std::unordered_map<uint32_t, std::pair<uint32_t, std::unique_ptr<db_handler>>> handlers_{};
	};
}  // namespace cov::io::v1
