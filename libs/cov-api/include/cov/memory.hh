// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once

#include <memory>
#include <utility>

namespace cov {
	template <typename T, typename... A>
	concept newable_with = requires(A&&... args) { new T(std::forward<A>(args)...); };

	// Same as std::make_unique and std::make_shared, but a mismatch between the arguments and the constructors of T
	// is reported at the call, instead of somewhere inside <memory>.
	template <typename T, typename... A>
	    requires newable_with<T, A...>
	inline std::unique_ptr<T> mk_unique(A&&... args) {
		return std::make_unique<T>(std::forward<A>(args)...);
	}

	template <typename T, typename... A>
	    requires newable_with<T, A...>
	inline std::shared_ptr<T> mk_shared(A&&... args) {
		return std::make_shared<T>(std::forward<A>(args)...);
	}
}  // namespace cov
