// Copyright (c) 2026 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#include <algorithm>
#include <charconv>
#include <cov/io/db_object.hh>
#include <cov/io/read_stream.hh>
#include <memory>
#include <optional>
#include <string>
#include <utility>

namespace cov::io {
	namespace {
		using namespace std::literals;

		struct typed_payload {
			std::string_view type{};
			git::bytes payload{};
		};

		std::optional<size_t> parse_size(std::string_view text) {
			// equal contents must have equal ids, so there is only one way to write a number
			if (text.empty() || (text.size() > 1 && text.front() == '0')) return std::nullopt;

			size_t result{};
			auto const end = text.data() + text.size();
			auto const [ptr, err] = std::from_chars(text.data(), end, result);
			if (ptr != end || err != std::errc{}) return std::nullopt;
			return result;
		}

		std::optional<typed_payload> parse_header(git::bytes data) {
			auto const text = std::string_view{reinterpret_cast<char const*>(data.data()), data.size()};
			auto const header = text.substr(0, text.find('\0'));
			if (header.size() == text.size()) return std::nullopt;

			auto const space = header.find(' ');
			if (space == std::string_view::npos) return std::nullopt;

			auto const type = header.substr(0, space);
			auto const is_letter = [](char c) { return c >= 'a' && c <= 'z'; };
			if (type.empty() || !std::all_of(type.begin(), type.end(), is_letter)) return std::nullopt;

			auto const payload = data.subview(header.size() + 1);
			if (parse_size(header.substr(space + 1)) != payload.size()) return std::nullopt;

			return typed_payload{.type = type, .payload = payload};
		}
	}  // namespace

	db_handler::~db_handler() = default;

	void db_object::add_handler(std::string_view type, std::unique_ptr<db_handler>&& handler) {
		if (!handler) {
			remove_handler(type);
			return;
		}

		handlers_.insert_or_assign(std::string{type}, std::move(handler));
	}

	void db_object::remove_handler(std::string_view type) {
		auto const it = handlers_.find(type);
		if (it != handlers_.end()) handlers_.erase(it);
	}

	ref_ptr<counted> db_object::load(git::oid_view id, git::bytes data, std::error_code& ec) const {
		if (v1::db_object::is_v1(data)) {
			bytes_read_stream in{data};
			return v1_.load(id, in, ec);
		}

		auto const parsed = parse_header(data);
		if (!parsed) {
			ec = make_error_code(errc::bad_syntax);
			return {};
		}

		auto const it = handlers_.find(parsed->type);
		if (it == handlers_.end()) {
			ec = make_error_code(errc::unknown_type);
			return {};
		}

		return it->second->load(id, parsed->payload, ec);
	}

	bool db_object::store(ref_ptr<counted> const& value, write_stream& out) const {
		if (!value) return false;

		for (auto const& [type, handler] : handlers_) {
			if (!handler->recognized(value)) continue;

			std::string payload{};
			if (!handler->store(value, payload)) return false;

			auto header = type + ' ' + std::to_string(payload.size());
			header.push_back('\0');
			return out.store(git::bytes{std::string_view{header}}) && out.store(git::bytes{std::string_view{payload}});
		}

		return v1_.store(value, out);
	}
}  // namespace cov::io
