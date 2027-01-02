// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include <cov/git2/bytes.hh>
#include <string>
#include <string_view>
#include <utility>

namespace hash {
	enum class algorithm {
		unknown,
		md5,
		sha1,
		sha256,
	};

	enum class matching {
		none,
		exactly,
		with_different_newlines,
	};

	// "md5", "sha", "sha1" or "sha256"; anything else is algorithm::unknown
	algorithm algorithm_from(std::string_view name) noexcept;

	std::pair<algorithm, std::string_view> parse_digest(std::string_view digest) noexcept;

	// Checks the data against hex-encoded hash, first as-is, then with
	// "\n" replaced by "\r\n" and finally with "\r\n" replaced by "\n"
	matching match(algorithm type, std::string_view hex, git::bytes data);

	// Same as above, with digest in "<algorithm>:<hex>" form, as used by the
	// coverage reports
	matching match(std::string_view digest, git::bytes data);

	// In the "<algorithm>:<hex>" form; empty for algorithm::unknown
	std::string digest_of(algorithm type, git::bytes data);
}  // namespace hash
