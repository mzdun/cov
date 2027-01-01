// Copyright (c) 2027 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <iconv.h>
#include <cerrno>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include "../encoding_impl.hh"

namespace cov::platform {
	namespace {
		class converter {
		public:
			explicit converter(std::string const& encoding) : handle_{iconv_open("UTF-8", encoding.c_str())} {}
			converter(converter const&) = delete;
			converter& operator=(converter const&) = delete;
			~converter() {
				if (*this) iconv_close(handle_);
			}

			explicit operator bool() const noexcept { return handle_ != invalid(); }

			// With no input, writes out whatever is still kept by the converter.
			// Returns 0 or errno.
			int convert(char** input, size_t* input_left, std::string& output) {
				while (true) {
					char buffer[1024];
					auto* out = buffer;
					auto out_left = std::size(buffer);
					auto const result = iconv(handle_, input, input_left, &out, &out_left);
					auto const error = result == static_cast<size_t>(-1) ? errno : 0;
					output.append(buffer, out);
					if (error != E2BIG) return error;
				}
			}

		private:
			static iconv_t invalid() noexcept {
				// NOLINTNEXTLINE(performance-no-int-to-ptr)
				return reinterpret_cast<iconv_t>(-1);
			}

			iconv_t handle_;
		};
	}  // namespace

	std::optional<std::string> to_utf8(std::string_view text, std::string const& encoding) {
		converter conv{encoding};
		if (!conv) return std::nullopt;

		std::string result{};
		result.reserve(text.size() * 2);

		// iconv does not write through the input, it is only missing the const
		auto* input = const_cast<char*>(text.data());
		auto left = text.size();
		while (left) {
			auto const error = conv.convert(&input, &left, result);
			if (!error) break;
			result.append("\xEF\xBF\xBD");
			if (error != EILSEQ) break;  // the last character is cut short
			++input;
			--left;
		}
		conv.convert(nullptr, nullptr, result);
		return result;
	}
}  // namespace cov::platform
