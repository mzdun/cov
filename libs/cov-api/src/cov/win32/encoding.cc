// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <Windows.h>
#include <icu.h>
#include <limits>
#include <optional>
#include <string>
#include <string_view>
#include "../encoding_impl.hh"

namespace cov::platform {
	namespace {
		using convert_type = decltype(&ucnv_convert);

		// There is no icu.dll before Windows 10 1903. It is also large and almost
		// never needed, so it is not linked to.
		convert_type load_convert() noexcept {
			auto const icu = LoadLibraryExW(L"icu.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
			if (!icu) return nullptr;  // GCOV_EXCL_LINE
			return reinterpret_cast<convert_type>(reinterpret_cast<void*>(GetProcAddress(icu, "ucnv_convert")));
		}
	}  // namespace

	std::optional<std::string> to_utf8(std::string_view text, std::string const& encoding) {
		static auto const convert = load_convert();
		if (!convert || text.size() > static_cast<size_t>((std::numeric_limits<int32_t>::max)()))
			return std::nullopt;  // GCOV_EXCL_LINE

		auto const length = static_cast<int32_t>(text.size());
		auto status = U_ZERO_ERROR;
		auto const needed = convert("UTF-8", encoding.c_str(), nullptr, 0, text.data(), length, &status);
		if (status != U_BUFFER_OVERFLOW_ERROR && U_FAILURE(status)) return std::nullopt;

		std::string result(static_cast<size_t>(needed), '\0');
		status = U_ZERO_ERROR;
		convert("UTF-8", encoding.c_str(), result.data(), needed, text.data(), length, &status);
		if (U_FAILURE(status)) return std::nullopt;  // GCOV_EXCL_LINE

		// For some of the encodings, ICU marks a single invalid byte with U+001A
		// instead of U+FFFD. Nobody puts it in a commit, but if it was there, it
		// is not possible to tell them apart.
		if (!text.contains('\x1A')) {
			for (auto pos = result.find('\x1A'); pos != std::string::npos; pos = result.find('\x1A', pos))
				result.replace(pos, 1, "\xEF\xBF\xBD");
		}
		return result;
	}
}  // namespace cov::platform
