// Copyright (c) 2023 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <fmt/format.h>
#include <git2/oid.h>
#include <algorithm>
#include <cstddef>
#include <iostream>
#include <string>

namespace git {
	template <typename OidLike>
	concept is_oid = requires(OidLike const& oid) {
		requires sizeof(oid.id) >= GIT_OID_SHA1_SIZE;
		requires sizeof(oid.id[0]) == 1;
	};

	template <typename OidLike>
	concept is_old_oid = requires(OidLike const& oid) {
		requires is_oid<OidLike>;
		requires sizeof(oid.id) == GIT_OID_SHA1_SIZE;
	};

	template <is_oid OidLike = git_oid>
	inline constexpr std::size_t size(OidLike const&) {
		static_assert(is_old_oid<OidLike>, "SHA-256 oids are not supported yet (mzdun/cov#109)");
		return GIT_OID_SHA1_SIZE;
	}

	inline constexpr unsigned char const* data(git_oid const& oid) { return oid.id; }

	template <typename Holder>
	struct basic_oid {
		std::string str() const {
			char buffer[GIT_OID_SHA1_HEXSIZE];
			git_oid_fmt(buffer, id_());
			return {buffer, buffer + GIT_OID_SHA1_HEXSIZE};
		}

		std::string str(unsigned length) const {
			char buffer[GIT_OID_SHA1_HEXSIZE];
			git_oid_nfmt(buffer, length, id_());
			return {buffer, buffer + length};
		}

		std::string path() const {
			char buffer[GIT_OID_SHA1_HEXSIZE + 1];
			git_oid_pathfmt(buffer, id_());
			return {buffer, buffer + GIT_OID_SHA1_HEXSIZE + 1};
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

		static oid from(std::string_view view) noexcept { return oid{view}; }

	private:
		explicit oid(std::string_view view) noexcept {
			auto const len = std::min(view.length(), static_cast<size_t>(GIT_OID_SHA1_HEXSIZE));
			if (len < GIT_OID_SHA1_HEXSIZE) {
				memset(id.id + len / 2, 0, GIT_OID_SHA1_SIZE - len);
			}
			git_oid_fromstr(&id, view.data());
		}
	};

	inline namespace literals {
		inline git::oid operator""_oid(const char* str, size_t len) {
			git_oid result{};
			if (len == GIT_OID_SHA1_HEXSIZE) git_oid_fromstr(&result, str);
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
