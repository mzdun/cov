// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <cov/git2/bytes.hh>
#include <cov/git2/oid.hh>
#include <cov/hash/sha1.hh>
#include <cov/hash/sha256.hh>
#include <variant>

namespace git {
	// Calculates an id of the type used by the repository
	class oid_hash {
	public:
		explicit oid_hash(git_oid_t type) {
			if (type == GIT_OID_SHA256) engine_.emplace<hash::sha256>();
		}

		void update(git::bytes data) noexcept {
			std::visit([data](auto& engine) { engine.update(data); }, engine_);
		}

		git::oid finalize() noexcept {
			return std::visit([](auto& engine) { return to_oid(engine.finalize()); }, engine_);
		}

	private:
		template <size_t Length>
		static git::oid to_oid(hash::digest_t<Length> const& digest) noexcept {
			static_assert(Length == GIT_OID_SHA1_SIZE || Length == GIT_OID_SHA256_SIZE);
			git::oid result{};
			git_oid_from_raw(&result.id, reinterpret_cast<unsigned char const*>(digest.data),
			                 Length == GIT_OID_SHA1_SIZE ? GIT_OID_SHA1 : GIT_OID_SHA256);
			return result;
		}

		std::variant<hash::sha1, hash::sha256> engine_{};
	};
}  // namespace git
