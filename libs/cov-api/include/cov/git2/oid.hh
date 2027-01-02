// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <fmt/format.h>
#include <git2/oid.h>
#include <algorithm>
#include <iostream>
#include <string>

namespace git {
	// Number of the digits in the entire id
	constexpr size_t hex_size(git_oid_t type) noexcept {
		return type == GIT_OID_SHA256 ? size_t{GIT_OID_SHA256_HEXSIZE} : size_t{GIT_OID_SHA1_HEXSIZE};
	}

	template <typename Holder>
	struct basic_oid {
		git_oid_t type() const noexcept { return static_cast<git_oid_t>(id_()->type); }

		size_t hex_size() const noexcept { return git::hex_size(type()); }

		std::string str() const {
			char buffer[GIT_OID_MAX_HEXSIZE];
			git_oid_fmt(buffer, id_());
			return {buffer, buffer + hex_size()};
		}

		std::string str(unsigned length) const {
			char buffer[GIT_OID_MAX_HEXSIZE];
			auto const count = std::min(size_t{length}, hex_size());
			git_oid_nfmt(buffer, count, id_());
			return {buffer, buffer + count};
		}

		std::string path() const {
			char buffer[GIT_OID_MAX_HEXSIZE + 1];
			git_oid_pathfmt(buffer, id_());
			return {buffer, buffer + hex_size() + 1};
		}

		bool is_zero() const noexcept { return git_oid_is_zero(id_()) != 0; }

		friend std::ostream& operator<<(std::ostream& out, basic_oid<Holder> const& id) { return out << id.str(); }

	private:
		git_oid const* id_() const noexcept { return static_cast<Holder const*>(this)->ptr(); }
	};

	struct oid : basic_oid<oid> {
		git_oid id = GIT_OID_SHA1_ZERO;
		constexpr oid() noexcept = default;
		explicit constexpr oid(git_oid const& ref) noexcept : id{ref} {}
		void assign(git_oid const& ref) noexcept { id = ref; }

		git_oid const* ptr() const noexcept { return &id; }

		bool operator==(oid const& rhs) const noexcept { return git_oid_equal(&id, &rhs.id); }

		inline bool operator==(git_oid const& rhs) const noexcept;

		// The length is never used to choose the type: a shortened id looks the
		// same in all of them. Zero, if the text is not an id of this type.
		static oid from(std::string_view view, git_oid_t type = GIT_OID_SHA1) noexcept {
			oid result{};
			if (git_oid_from_prefix(&result.id, view.data(), view.length(), type)) return oid{};
			return result;
		}
	};

	inline namespace literals {
		inline git::oid operator""_oid(const char* str, size_t len) {
			git_oid result = GIT_OID_SHA1_ZERO;
			// this is always the entire id
			if (len == GIT_OID_SHA1_HEXSIZE) git_oid_from_string(&result, str, GIT_OID_SHA1);
			if (len == GIT_OID_SHA256_HEXSIZE) git_oid_from_string(&result, str, GIT_OID_SHA256);
			return git::oid{result};
		}
	}  // namespace literals

	struct oid_view : basic_oid<oid_view> {
		git_oid const* ref{};
		oid_view() = delete;
		oid_view(git_oid const& ref) : ref{&ref} {}
		oid_view(git::oid const& ref) : ref{&ref.id} {}

		git_oid const* ptr() const noexcept { return ref; }

		bool operator==(oid_view const& rhs) const noexcept { return git_oid_equal(ref, rhs.ref); }

		bool operator==(git::oid const& rhs) const noexcept { return *this == oid_view{rhs}; }

		bool operator==(git_oid const& rhs) const noexcept { return *this == oid_view{rhs}; }

		bool operator==(git_oid const* rhs) const noexcept { return rhs && *this == oid_view{*rhs}; }

		git::oid oid() const { return git::oid{*ref}; }
	};

	inline bool oid::operator==(git_oid const& rhs) const noexcept { return oid_view{*this} == oid_view{rhs}; }
}  // namespace git

namespace fmt {
	template <typename Holder>
	struct formatter_impl {
		constexpr auto parse(format_parse_context& ctx) -> decltype(ctx.begin()) {
			auto it = ctx.begin(), end = ctx.end();
			while (it != end && *it != '}')
				++it;
			return it;
		}

		template <typename FormatContext>
		constexpr auto format(git::basic_oid<Holder> const& id, FormatContext& ctx) const -> decltype(ctx.out()) {
			return fmt::format_to(ctx.out(), "{}", id.str());
		}
	};

	template <>
	struct formatter<git::oid> : formatter_impl<git::oid> {};

	template <>
	struct formatter<git::oid_view> : formatter_impl<git::oid_view> {};

	template <>
	struct formatter<git_oid> {
		constexpr auto parse(format_parse_context& ctx) -> decltype(ctx.begin()) {
			auto it = ctx.begin(), end = ctx.end();
			while (it != end && *it != '}')
				++it;
			return it;
		}

		template <typename FormatContext>
		constexpr auto format(git_oid const& id, FormatContext& ctx) const -> decltype(ctx.out()) {
			return fmt::format_to(ctx.out(), "{}", git::oid_view{id}.str());
		}
	};
}  // namespace fmt
