// Copyright (c) 2022 Marcin Zdun
// This code is licensed under MIT license (see LICENSE for details)

#pragma once
#include "hilite/syntax/cxx.hh"

#define HL_CXX(TOKEN) {hl::cxx::TOKEN, #TOKEN##s}

namespace lighter::testing {
	static hilite_ctx const cxx_ctx{"HL_CXX"sv, "cxx"sv};

#define TOK_(x) using tok_cxx_##x = tok_<hl::cxx::token::x>;
	CXX_HILITE_TOKENS(TOK_)
#undef TOK_

	static hilite_test const cxx[] = {
	    {
	        "hello-world.cc"sv,
	        R"(#include <iostream>

int main() {
    std::cout << "Hello, World!\n";
})"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(system_header_name)},
	            .lines{
	                hl_line{0u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 8u}},
	                                      text_span{8u, 9u}, tok_cxx_system_header_name{text_span{9u, 19u}}}}},
	                hl_line{20u, {}},
	                hl_line{
	                    21u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, text_span{3u, 4u}, tok_cxx_identifier{text_span{4u, 8u}},
	                     tok_cxx_punctuator{text_span{8u, 9u}}, tok_cxx_punctuator{text_span{9u, 10u}},
	                     text_span{10u, 11u}, tok_cxx_punctuator{text_span{11u, 12u}}},
	                },
	                hl_line{
	                    34u,
	                    {text_span{0u, 4u}, tok_cxx_identifier{text_span{4u, 7u}},
	                     tok_cxx_punctuator{text_span{7u, 9u}}, tok_cxx_known_ident_1{text_span{9u, 13u}},
	                     text_span{13u, 14u}, tok_cxx_punctuator{text_span{14u, 16u}}, text_span{16u, 17u},
	                     tok_cxx_string{tok_cxx_string_delim{text_span{17u, 18u}}, text_span{18u, 31u},
	                                    tok_cxx_escape_sequence{text_span{31u, 33u}},
	                                    tok_cxx_string_delim{text_span{33u, 34u}}},
	                     tok_cxx_punctuator{text_span{34u, 35u}}},
	                },
	                hl_line{70u, {tok_cxx_punctuator{text_span{0u, 1u}}}},
	            },
	        },
	    },
	    {
	        "hello-world-local.cc"sv,
	        R"(#include "iostream"

int main() {
    std::cout << "Hello, World!\n";
})"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(local_header_name)},
	            .lines{
	                hl_line{0u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 8u}},
	                                      text_span{8u, 9u}, tok_cxx_local_header_name{text_span{9u, 19u}}}}},
	                hl_line{20u, {}},
	                hl_line{
	                    21u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, text_span{3u, 4u}, tok_cxx_identifier{text_span{4u, 8u}},
	                     tok_cxx_punctuator{text_span{8u, 9u}}, tok_cxx_punctuator{text_span{9u, 10u}},
	                     text_span{10u, 11u}, tok_cxx_punctuator{text_span{11u, 12u}}},
	                },
	                hl_line{
	                    34u,
	                    {text_span{0u, 4u}, tok_cxx_identifier{text_span{4u, 7u}},
	                     tok_cxx_punctuator{text_span{7u, 9u}}, tok_cxx_known_ident_1{text_span{9u, 13u}},
	                     text_span{13u, 14u}, tok_cxx_punctuator{text_span{14u, 16u}}, text_span{16u, 17u},
	                     tok_cxx_string{tok_cxx_string_delim{text_span{17u, 18u}}, text_span{18u, 31u},
	                                    tok_cxx_escape_sequence{text_span{31u, 33u}},
	                                    tok_cxx_string_delim{text_span{33u, 34u}}},
	                     tok_cxx_punctuator{text_span{34u, 35u}}},
	                },
	                hl_line{70u, {tok_cxx_punctuator{text_span{0u, 1u}}}},
	            },
	        },
	    },
	    {
	        "include/x-macro.h"sv,
	        R"(#define CXX_TOKENS(X)                                  \
	X(deleted_newline) /*slash followed by a newline*/ \
	X(local_header_name)                               \
	X(system_header_name)                              \
	X(universal_character_name)                        \
	X(macro_name)                                      \
	X(macro_arg_list)                                  \
	X(macro_arg)                                       \
	X(macro_va_args)                                   \
	X(macro_replacement)

#define CXX_HILITE_TOKENS(X) \
	HILITE_TOKENS(X)         \
	CXX_TOKENS(X)
)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline), HL_CXX(macro_name), HL_CXX(macro_arg_list), HL_CXX(macro_arg),
	                  HL_CXX(macro_replacement)},
	            .lines{
	                hl_line{0u,
	                        {tok_cxx_meta{
	                            text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}}, text_span{7u, 8u},
	                            tok_cxx_macro_name{text_span{8u, 18u}},
	                            tok_cxx_macro_arg_list{text_span{18u, 19u}, tok_cxx_macro_arg{text_span{19u, 20u}},
	                                                   text_span{20u, 21u}},
	                            text_span{21u, 55u}, tok_cxx_deleted_newline{text_span{55u, 56u}}}}},
	                hl_line{57u,
	                        {tok_cxx_meta{
	                            text_span{0u, 1u},
	                            tok_cxx_macro_replacement{
	                                tok_cxx_identifier{text_span{1u, 2u}}, tok_cxx_punctuator{text_span{2u, 3u}},
	                                tok_cxx_identifier{text_span{3u, 18u}}, tok_cxx_punctuator{text_span{18u, 19u}},
	                                text_span{19u, 20u}, tok_cxx_block_comment{text_span{20u, 51u}},
	                                text_span{51u, 52u}, tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{111u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 20u}},
	                            tok_cxx_punctuator{text_span{20u, 21u}}, text_span{21u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{165u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 21u}},
	                            tok_cxx_punctuator{text_span{21u, 22u}}, text_span{22u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{219u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 27u}},
	                            tok_cxx_punctuator{text_span{27u, 28u}}, text_span{28u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{273u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 13u}},
	                            tok_cxx_punctuator{text_span{13u, 14u}}, text_span{14u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{327u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 17u}},
	                            tok_cxx_punctuator{text_span{17u, 18u}}, text_span{18u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{381u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 12u}},
	                            tok_cxx_punctuator{text_span{12u, 13u}}, text_span{13u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{435u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 16u}},
	                            tok_cxx_punctuator{text_span{16u, 17u}}, text_span{17u, 52u},
	                            tok_cxx_deleted_newline{text_span{52u, 53u}}}}}},
	                hl_line{489u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 2u}},
	                            tok_cxx_punctuator{text_span{2u, 3u}}, tok_cxx_identifier{text_span{3u, 20u}},
	                            tok_cxx_punctuator{text_span{20u, 21u}}}}}},
	                hl_line{511u, {}},
	                hl_line{512u,
	                        {tok_cxx_meta{
	                            text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}}, text_span{7u, 8u},
	                            tok_cxx_macro_name{text_span{8u, 25u}},
	                            tok_cxx_macro_arg_list{text_span{25u, 26u}, tok_cxx_macro_arg{text_span{26u, 27u}},
	                                                   text_span{27u, 28u}},
	                            text_span{28u, 29u}, tok_cxx_deleted_newline{text_span{29u, 30u}}}}},
	                hl_line{543u,
	                        {tok_cxx_meta{
	                            text_span{0u, 1u},
	                            tok_cxx_macro_replacement{tok_cxx_identifier{text_span{1u, 14u}},
	                                                      tok_cxx_punctuator{text_span{14u, 15u}},
	                                                      tok_cxx_identifier{text_span{15u, 16u}},
	                                                      tok_cxx_punctuator{text_span{16u, 17u}}, text_span{17u, 26u},
	                                                      tok_cxx_deleted_newline{text_span{26u, 27u}}}}}},
	                hl_line{571u,
	                        {tok_cxx_meta{tok_cxx_macro_replacement{
	                            text_span{0u, 1u}, tok_cxx_identifier{text_span{1u, 11u}},
	                            tok_cxx_punctuator{text_span{11u, 12u}}, tok_cxx_identifier{text_span{12u, 13u}},
	                            tok_cxx_punctuator{text_span{13u, 14u}}}}}},
	                hl_line{586u, {}},
	            },
	        },
	    },
	    {
	        "line-comment.cpp"sv,
	        R"(// line comment
auto const PI = 3.14159; // another comment, \
continued to next line)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline)},
	            .lines{
	                hl_line{0u, {tok_cxx_line_comment{text_span{0u, 15u}}}},
	                hl_line{
	                    16u,
	                    {tok_cxx_keyword{text_span{0u, 4u}}, text_span{4u, 5u}, tok_cxx_keyword{text_span{5u, 10u}},
	                     text_span{10u, 11u}, tok_cxx_identifier{text_span{11u, 13u}}, text_span{13u, 14u},
	                     tok_cxx_punctuator{text_span{14u, 15u}}, text_span{15u, 16u},
	                     tok_cxx_number{text_span{16u, 17u}}, tok_cxx_number{text_span{17u, 23u}},
	                     tok_cxx_punctuator{text_span{23u, 24u}}, text_span{24u, 25u},
	                     tok_cxx_line_comment{text_span{25u, 45u}, tok_cxx_deleted_newline{text_span{45u, 46u}}}},
	                },
	                hl_line{63u, {tok_cxx_line_comment{text_span{0u, 22u}}}},
	            },
	        },
	    },
	    {
	        "characters.hxx"sv,
	        R"('a'; '\n'; u8'🍌'; L'W', 'x'_suffix;)"sv,
	        cxx_ctx,
	        {
	            .dict{},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_character{tok_cxx_char_delim{text_span{0u, 1u}}, text_span{1u, 2u},
	                                       tok_cxx_char_delim{text_span{2u, 3u}}},
	                     tok_cxx_punctuator{text_span{3u, 4u}}, text_span{4u, 5u},
	                     tok_cxx_character{tok_cxx_char_delim{text_span{5u, 6u}},
	                                       tok_cxx_escape_sequence{text_span{6u, 8u}},
	                                       tok_cxx_char_delim{text_span{8u, 9u}}},
	                     tok_cxx_punctuator{text_span{9u, 10u}}, text_span{10u, 11u},
	                     tok_cxx_character{tok_cxx_char_encoding{text_span{11u, 13u}},
	                                       tok_cxx_char_delim{text_span{13u, 14u}}, text_span{14u, 18u},
	                                       tok_cxx_char_delim{text_span{18u, 19u}}},
	                     tok_cxx_punctuator{text_span{19u, 20u}}, text_span{20u, 21u},
	                     tok_cxx_character{tok_cxx_char_encoding{text_span{21u, 22u}},
	                                       tok_cxx_char_delim{text_span{22u, 23u}}, text_span{23u, 24u},
	                                       tok_cxx_char_delim{text_span{24u, 25u}}},
	                     tok_cxx_punctuator{text_span{25u, 26u}}, text_span{26u, 27u},
	                     tok_cxx_character{tok_cxx_char_delim{text_span{27u, 28u}}, text_span{28u, 29u},
	                                       tok_cxx_char_delim{text_span{29u, 30u}},
	                                       tok_cxx_char_udl{text_span{30u, 37u}}},
	                     tok_cxx_punctuator{text_span{37u, 38u}}},
	                },
	            },
	        },
	    },
	    {
	        "bad-characters.hxx"sv,
	        R"('\xGG';
'\ubad';
'\U1234123';
'\)"sv,
	        cxx_ctx,
	        {
	            .dict{},
	            .lines{
	                hl_line{0u, {text_span{0u, 7u}}},
	                hl_line{8u, {text_span{0u, 8u}}},
	                hl_line{17u, {text_span{0u, 12u}}},
	                hl_line{30u, {text_span{0u, 2u}}},
	            },
	        },
	    },
	    {
	        "strings.c++"sv,
	        R"(u8"oct: \033[m; another octs: \5 \23 \76 \664 hex: \x1B[m;"sv;
u"banana: \uD83C\uDF4C"sv;
U"banana: \U0001F34C"sv;
"split\
-string";)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline), HL_CXX(universal_character_name)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_string{
	                         tok_cxx_string_encoding{text_span{0u, 2u}}, tok_cxx_string_delim{text_span{2u, 3u}},
	                         text_span{3u, 8u}, tok_cxx_escape_sequence{text_span{8u, 12u}}, text_span{12u, 30u},
	                         tok_cxx_escape_sequence{text_span{30u, 32u}}, text_span{32u, 33u},
	                         tok_cxx_escape_sequence{text_span{33u, 36u}}, text_span{36u, 37u},
	                         tok_cxx_escape_sequence{text_span{37u, 40u}}, text_span{40u, 41u},
	                         tok_cxx_escape_sequence{text_span{41u, 45u}}, text_span{45u, 51u},
	                         tok_cxx_escape_sequence{text_span{51u, 55u}}, text_span{55u, 58u},
	                         tok_cxx_string_delim{text_span{58u, 59u}}, tok_cxx_string_udl{text_span{59u, 61u}}},
	                     tok_cxx_punctuator{text_span{61u, 62u}}},
	                },
	                hl_line{
	                    63u,
	                    {tok_cxx_string{
	                         tok_cxx_string_encoding{text_span{0u, 1u}}, tok_cxx_string_delim{text_span{1u, 2u}},
	                         text_span{2u, 10u}, tok_cxx_universal_character_name{text_span{10u, 16u}},
	                         tok_cxx_universal_character_name{text_span{16u, 22u}},
	                         tok_cxx_string_delim{text_span{22u, 23u}}, tok_cxx_string_udl{text_span{23u, 25u}}},
	                     tok_cxx_punctuator{text_span{25u, 26u}}},
	                },
	                hl_line{
	                    90u,
	                    {tok_cxx_string{
	                         tok_cxx_string_encoding{text_span{0u, 1u}}, tok_cxx_string_delim{text_span{1u, 2u}},
	                         text_span{2u, 10u}, tok_cxx_universal_character_name{text_span{10u, 20u}},
	                         tok_cxx_string_delim{text_span{20u, 21u}}, tok_cxx_string_udl{text_span{21u, 23u}}},
	                     tok_cxx_punctuator{text_span{23u, 24u}}},
	                },
	                hl_line{115u,
	                        {tok_cxx_string{tok_cxx_string_delim{text_span{0u, 1u}}, text_span{1u, 6u},
	                                        tok_cxx_deleted_newline{text_span{6u, 7u}}}}},
	                hl_line{
	                    123u,
	                    {tok_cxx_string{text_span{0u, 7u}, tok_cxx_string_delim{text_span{7u, 8u}}},
	                     tok_cxx_punctuator{text_span{8u, 9u}}},
	                },
	            },
	        },
	    },
	    {
	        "bad-strings.c++"sv,
	        R"(u8"starts here\\\
continues here
does not end here"sv;
R"delim(and that is it)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_identifier{text_span{0u, 2u}}, text_span{2u, 14u},
	                     tok_cxx_escape_sequence{text_span{14u, 16u}}, tok_cxx_deleted_newline{text_span{16u, 17u}}},
	                },
	                hl_line{
	                    18u,
	                    {tok_cxx_identifier{text_span{0u, 9u}}, text_span{9u, 10u},
	                     tok_cxx_identifier{text_span{10u, 14u}}},
	                },
	                hl_line{
	                    33u,
	                    {tok_cxx_identifier{text_span{0u, 4u}}, text_span{4u, 5u},
	                     tok_cxx_punctuator{text_span{5u, 8u}}, text_span{8u, 9u},
	                     tok_cxx_identifier{text_span{9u, 12u}}, text_span{12u, 13u},
	                     tok_cxx_identifier{text_span{13u, 17u}}, text_span{17u, 21u}},
	                },
	                hl_line{
	                    55u,
	                    {tok_cxx_identifier{text_span{0u, 1u}}, text_span{1u, 22u}},
	                },
	            },
	        },
	    },
	    {
	        "raw-strings.cpp"sv,
	        R"(u8R"prefix(oct: \033[m; hex: \x1B[m;)prefix"
LR"prefix(content)not yet)prefix"
)"
	        R"--=--(R"(without
prefix)"
R"(line \
continuations \
returned)"sv;)--=--"sv,

	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline)},
	            .lines{
	                hl_line{0u,
	                        {tok_cxx_raw_string{tok_cxx_string_encoding{text_span{0u, 2u}},
	                                            tok_cxx_string_delim{text_span{2u, 11u}}, text_span{11u, 36u},
	                                            tok_cxx_string_delim{text_span{36u, 44u}}}}},
	                hl_line{45u,
	                        {tok_cxx_raw_string{tok_cxx_string_encoding{text_span{0u, 1u}},
	                                            tok_cxx_string_delim{text_span{1u, 10u}}, text_span{10u, 25u},
	                                            tok_cxx_string_delim{text_span{25u, 33u}}}}},
	                hl_line{79u, {tok_cxx_raw_string{tok_cxx_string_delim{text_span{0u, 3u}}, text_span{3u, 10u}}}},
	                hl_line{90u, {tok_cxx_raw_string{text_span{0u, 6u}, tok_cxx_string_delim{text_span{6u, 8u}}}}},
	                hl_line{99u,
	                        {tok_cxx_raw_string{tok_cxx_string_delim{text_span{0u, 3u}}, text_span{3u, 8u},
	                                            tok_cxx_deleted_newline{text_span{8u, 9u}}}}},
	                hl_line{109u,
	                        {tok_cxx_raw_string{text_span{0u, 14u}, tok_cxx_deleted_newline{text_span{14u, 15u}}}}},
	                hl_line{
	                    125u,
	                    {tok_cxx_raw_string{text_span{0u, 8u}, tok_cxx_string_delim{text_span{8u, 10u}},
	                                        tok_cxx_string_udl{text_span{10u, 12u}}},
	                     tok_cxx_punctuator{text_span{12u, 13u}}},
	                },
	            },
	        },
	    },
	    {
	        "va-args.C"sv,
	        "#define outer(...) inner(__VA_ARGS__)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(macro_name), HL_CXX(macro_arg_list), HL_CXX(macro_va_args), HL_CXX(macro_replacement)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_meta{
	                        text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}}, text_span{7u, 8u},
	                        tok_cxx_macro_name{text_span{8u, 13u}},
	                        tok_cxx_macro_arg_list{text_span{13u, 14u}, tok_cxx_macro_va_args{text_span{14u, 17u}},
	                                               text_span{17u, 18u}},
	                        text_span{18u, 19u},
	                        tok_cxx_macro_replacement{
	                            tok_cxx_identifier{text_span{19u, 24u}}, tok_cxx_punctuator{text_span{24u, 25u}},
	                            tok_cxx_identifier{text_span{25u, 36u}}, tok_cxx_punctuator{text_span{36u, 37u}}}}}},
	            },
	        },
	    },
	    {
	        "control-lines.cpp"sv,
	        R"(#pragma something, something, the Dark Side

#include <system>
#include "local"

#define MACRO
#	undef MACRO

#define ARG_LESS() X

#if expression
#else
#endif

#ifdef MACRO
#elifdef ANOTHER_MACRO
#endif

#ifndef MACRO
#elifndef ANOTHER_MACRO
#endif

#line 234 "file.h"

#error I'm afraid, Dave
)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(local_header_name), HL_CXX(system_header_name), HL_CXX(macro_name), HL_CXX(macro_arg_list),
	                  HL_CXX(macro_replacement)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}}, text_span{7u, 8u},
	                                  tok_cxx_identifier{text_span{8u, 17u}}, tok_cxx_punctuator{text_span{17u, 18u}},
	                                  text_span{18u, 19u}, tok_cxx_identifier{text_span{19u, 28u}},
	                                  tok_cxx_punctuator{text_span{28u, 29u}}, text_span{29u, 30u},
	                                  tok_cxx_identifier{text_span{30u, 33u}}, text_span{33u, 34u},
	                                  tok_cxx_identifier{text_span{34u, 38u}}, text_span{38u, 39u},
	                                  tok_cxx_identifier{text_span{39u, 43u}}}}},
	                hl_line{44u, {}},
	                hl_line{45u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 8u}},
	                                      text_span{8u, 9u}, tok_cxx_system_header_name{text_span{9u, 17u}}}}},
	                hl_line{63u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 8u}},
	                                      text_span{8u, 9u}, tok_cxx_local_header_name{text_span{9u, 16u}}}}},
	                hl_line{80u, {}},
	                hl_line{81u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}},
	                                      text_span{7u, 8u}, tok_cxx_macro_name{text_span{8u, 13u}}}}},
	                hl_line{95u,
	                        {tok_cxx_meta{text_span{0u, 2u}, tok_cxx_meta_identifier{text_span{2u, 7u}},
	                                      text_span{7u, 8u}, tok_cxx_macro_name{text_span{8u, 13u}}}}},
	                hl_line{109u, {}},
	                hl_line{110u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}},
	                                      text_span{7u, 8u}, tok_cxx_macro_name{text_span{8u, 16u}},
	                                      tok_cxx_macro_arg_list{text_span{16u, 18u}}, text_span{18u, 19u},
	                                      tok_cxx_identifier{tok_cxx_macro_replacement{text_span{19u, 20u}}}}}},
	                hl_line{131u, {}},
	                hl_line{132u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 3u}},
	                                      text_span{3u, 4u}, tok_cxx_identifier{text_span{4u, 14u}}}}},
	                hl_line{147u, {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 5u}}}}},
	                hl_line{153u, {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 6u}}}}},
	                hl_line{160u, {}},
	                hl_line{161u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 6u}},
	                                      text_span{6u, 7u}, tok_cxx_macro_name{text_span{7u, 12u}}}}},
	                hl_line{174u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 8u}},
	                                      text_span{8u, 9u}, tok_cxx_macro_name{text_span{9u, 22u}}}}},
	                hl_line{197u, {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 6u}}}}},
	                hl_line{204u, {}},
	                hl_line{205u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 7u}},
	                                      text_span{7u, 8u}, tok_cxx_macro_name{text_span{8u, 13u}}}}},
	                hl_line{219u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 9u}},
	                                      text_span{9u, 10u}, tok_cxx_macro_name{text_span{10u, 23u}}}}},
	                hl_line{243u, {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 6u}}}}},
	                hl_line{250u, {}},
	                hl_line{251u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 5u}},
	                                      text_span{5u, 6u}, tok_cxx_number{text_span{6u, 9u}}, text_span{9u, 10u},
	                                      tok_cxx_string{tok_cxx_string_delim{text_span{10u, 11u}}, text_span{11u, 17u},
	                                                     tok_cxx_string_delim{text_span{17u, 18u}}}}}},
	                hl_line{270u, {}},
	                hl_line{
	                    271u,
	                    {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 6u}}, text_span{6u, 7u},
	                                  tok_cxx_identifier{text_span{7u, 8u}}},
	                     text_span{8u, 23u}},
	                },
	                hl_line{295u, {}},
	            },
	        },
	    },
	    {
	        "splice-idents.cpp"sv,
	        R"(int func(std::ve\
ctor<int> cons\
t& in) {
	ret\
urn;
})"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, text_span{3u, 4u}, tok_cxx_identifier{text_span{4u, 8u}},
	                     tok_cxx_punctuator{text_span{8u, 9u}}, tok_cxx_identifier{text_span{9u, 12u}},
	                     tok_cxx_punctuator{text_span{12u, 14u}},
	                     tok_cxx_known_ident_1{text_span{14u, 16u}, tok_cxx_deleted_newline{text_span{16u, 17u}}}},
	                },
	                hl_line{
	                    18u,
	                    {tok_cxx_known_ident_1{text_span{0u, 4u}}, tok_cxx_punctuator{text_span{4u, 5u}},
	                     tok_cxx_keyword{text_span{5u, 8u}}, tok_cxx_punctuator{text_span{8u, 9u}}, text_span{9u, 10u},
	                     tok_cxx_keyword{text_span{10u, 14u}, tok_cxx_deleted_newline{text_span{14u, 15u}}}},
	                },
	                hl_line{
	                    34u,
	                    {tok_cxx_keyword{text_span{0u, 1u}}, tok_cxx_punctuator{text_span{1u, 2u}}, text_span{2u, 3u},
	                     tok_cxx_identifier{text_span{3u, 5u}}, tok_cxx_punctuator{text_span{5u, 6u}},
	                     text_span{6u, 7u}, tok_cxx_punctuator{text_span{7u, 8u}}},
	                },
	                hl_line{
	                    43u,
	                    {text_span{0u, 1u},
	                     tok_cxx_keyword{text_span{1u, 4u}, tok_cxx_deleted_newline{text_span{4u, 5u}}}},
	                },
	                hl_line{
	                    49u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, tok_cxx_punctuator{text_span{3u, 4u}}},
	                },
	                hl_line{54u, {tok_cxx_punctuator{text_span{0u, 1u}}}},
	            },
	        },
	    },
	    {
	        "splice-idents-other-eols.cpp"sv,
	        "int func(std::ve\\\r\n"
	        "ctor<int> cons\\\r"
	        "t& in) {\n"
	        "	ret\\\r\n"
	        "urn;\n"
	        "}"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, text_span{3u, 4u}, tok_cxx_identifier{text_span{4u, 8u}},
	                     tok_cxx_punctuator{text_span{8u, 9u}}, tok_cxx_identifier{text_span{9u, 12u}},
	                     tok_cxx_punctuator{text_span{12u, 14u}},
	                     tok_cxx_known_ident_1{text_span{14u, 16u}, tok_cxx_deleted_newline{text_span{16u, 17u}}}},
	                },
	                hl_line{
	                    19u,
	                    {tok_cxx_known_ident_1{text_span{0u, 4u}}, tok_cxx_punctuator{text_span{4u, 5u}},
	                     tok_cxx_keyword{text_span{5u, 8u}}, tok_cxx_punctuator{text_span{8u, 9u}}, text_span{9u, 10u},
	                     tok_cxx_keyword{text_span{10u, 14u}, tok_cxx_deleted_newline{text_span{14u, 15u}}}},
	                },
	                hl_line{
	                    35u,
	                    {tok_cxx_keyword{text_span{0u, 1u}}, tok_cxx_punctuator{text_span{1u, 2u}}, text_span{2u, 3u},
	                     tok_cxx_identifier{text_span{3u, 5u}}, tok_cxx_punctuator{text_span{5u, 6u}},
	                     text_span{6u, 7u}, tok_cxx_punctuator{text_span{7u, 8u}}},
	                },
	                hl_line{
	                    44u,
	                    {text_span{0u, 1u},
	                     tok_cxx_keyword{text_span{1u, 4u}, tok_cxx_deleted_newline{text_span{4u, 5u}}}},
	                },
	                hl_line{
	                    51u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, tok_cxx_punctuator{text_span{3u, 4u}}},
	                },
	                hl_line{56u, {tok_cxx_punctuator{text_span{0u, 1u}}}},
	            },
	        },
	    },
	    {
	        "module-export.cpp"sv,
	        R"(module ; 
// global fragment

export module name . that : song;
// module fragment

module :private;
//private fragment
)"sv,
	        cxx_ctx,
	        {
	            .dict{},
	            .lines{
	                hl_line{0u,
	                        {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 7u},
	                                      tok_cxx_punctuator{text_span{7u, 8u}}, text_span{8u, 9u}}}},
	                hl_line{10u, {tok_cxx_line_comment{text_span{0u, 18u}}}},
	                hl_line{29u, {}},
	                hl_line{
	                    30u,
	                    {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 7u},
	                                  tok_cxx_keyword{text_span{7u, 13u}}, text_span{13u, 14u},
	                                  tok_cxx_module_name{tok_cxx_identifier{text_span{14u, 18u}}, text_span{18u, 19u},
	                                                      tok_cxx_punctuator{text_span{19u, 20u}}, text_span{20u, 21u},
	                                                      tok_cxx_identifier{text_span{21u, 25u}}, text_span{25u, 26u},
	                                                      tok_cxx_punctuator{text_span{26u, 27u}}, text_span{27u, 28u},
	                                                      tok_cxx_identifier{text_span{28u, 32u}}},
	                                  tok_cxx_punctuator{text_span{32u, 33u}}}}},
	                hl_line{64u, {tok_cxx_line_comment{text_span{0u, 18u}}}},
	                hl_line{83u, {}},
	                hl_line{
	                    84u,
	                    {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 8u},
	                                  tok_cxx_keyword{text_span{8u, 15u}}, tok_cxx_punctuator{text_span{15u, 16u}}}}},
	                hl_line{101u, {tok_cxx_line_comment{text_span{0u, 18u}}}},
	                hl_line{120u, {}},
	            },
	        },
	    },
	    {
	        "re-export.cpp"sv,
	        R"(import <system>;
import "local";
import not.a.module
export import some.module;
export import :part;
)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(local_header_name), HL_CXX(system_header_name)},
	            .lines{
	                hl_line{0u,
	                        {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 7u},
	                                      tok_cxx_system_header_name{text_span{7u, 15u}},
	                                      tok_cxx_punctuator{text_span{15u, 16u}}}}},
	                hl_line{17u,
	                        {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 7u},
	                                      tok_cxx_local_header_name{text_span{7u, 14u}},
	                                      tok_cxx_punctuator{text_span{14u, 15u}}}}},
	                hl_line{
	                    33u,
	                    {tok_cxx_identifier{text_span{0u, 6u}}, text_span{6u, 7u},
	                     tok_cxx_punctuator{text_span{7u, 10u}}, tok_cxx_punctuator{text_span{10u, 11u}},
	                     tok_cxx_identifier{text_span{11u, 12u}}, tok_cxx_punctuator{text_span{12u, 13u}},
	                     tok_cxx_identifier{text_span{13u, 19u}}},
	                },
	                hl_line{53u,
	                        {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 7u},
	                                      tok_cxx_keyword{text_span{7u, 13u}}, text_span{13u, 14u},
	                                      tok_cxx_module_name{tok_cxx_identifier{text_span{14u, 18u}},
	                                                          tok_cxx_punctuator{text_span{18u, 19u}},
	                                                          tok_cxx_identifier{text_span{19u, 25u}}},
	                                      tok_cxx_punctuator{text_span{25u, 26u}}}}},
	                hl_line{80u,
	                        {tok_cxx_meta{tok_cxx_keyword{text_span{0u, 6u}}, text_span{6u, 7u},
	                                      tok_cxx_keyword{text_span{7u, 13u}}, text_span{13u, 14u},
	                                      tok_cxx_module_name{tok_cxx_punctuator{text_span{14u, 15u}},
	                                                          tok_cxx_identifier{text_span{15u, 19u}}},
	                                      tok_cxx_punctuator{text_span{19u, 20u}}}}},
	                hl_line{101u, {}},
	            },
	        },
	    },
	    {
	        "known-idents.cpp"sv,
	        R"(and not or_eq xor
uintmax_t int32_t byte declval float16_t
jthread expected flat_map u8string bad_weak_ptr
same_as range sortable
)"sv,
	        cxx_ctx,
	        {
	            .dict{},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_punctuator{text_span{0u, 3u}}, text_span{3u, 4u},
	                     tok_cxx_punctuator{text_span{4u, 7u}}, text_span{7u, 8u},
	                     tok_cxx_punctuator{text_span{8u, 13u}}, text_span{13u, 14u},
	                     tok_cxx_punctuator{text_span{14u, 17u}}},
	                },
	                hl_line{
	                    18u,
	                    {tok_cxx_known_ident_3{text_span{0u, 9u}}, text_span{9u, 10u},
	                     tok_cxx_known_ident_3{text_span{10u, 17u}}, text_span{17u, 18u},
	                     tok_cxx_known_ident_3{text_span{18u, 22u}}, text_span{22u, 23u},
	                     tok_cxx_known_ident_3{text_span{23u, 30u}}, text_span{30u, 31u},
	                     tok_cxx_known_ident_3{text_span{31u, 40u}}},
	                },
	                hl_line{
	                    59u,
	                    {tok_cxx_known_ident_1{text_span{0u, 7u}}, text_span{7u, 8u},
	                     tok_cxx_identifier{text_span{8u, 16u}}, text_span{16u, 17u},
	                     tok_cxx_known_ident_1{text_span{17u, 25u}}, text_span{25u, 26u},
	                     tok_cxx_known_ident_1{text_span{26u, 34u}}, text_span{34u, 35u},
	                     tok_cxx_known_ident_1{text_span{35u, 47u}}},
	                },
	                hl_line{
	                    107u,
	                    {tok_cxx_known_ident_2{text_span{0u, 7u}}, text_span{7u, 8u},
	                     tok_cxx_identifier{text_span{8u, 13u}}, text_span{13u, 14u},
	                     tok_cxx_known_ident_2{text_span{14u, 22u}}},
	                },
	                hl_line{130u, {}},
	            },
	        },
	    },
	    {
	        "delimited-escapes.cpp"sv,
	        R"("\x{1B}[m \o{33} \u{1F34C} \N{LATIN SMALL LETTER A} \N \o";
'\u{41}'; '\x{}';)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(universal_character_name)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_string{
	                         tok_cxx_string_delim{text_span{0u, 1u}}, tok_cxx_escape_sequence{text_span{1u, 7u}},
	                         text_span{7u, 10u}, tok_cxx_escape_sequence{text_span{10u, 16u}}, text_span{16u, 17u},
	                         tok_cxx_universal_character_name{text_span{17u, 26u}}, text_span{26u, 27u},
	                         tok_cxx_universal_character_name{text_span{27u, 51u}}, text_span{51u, 52u},
	                         tok_cxx_escape_sequence{text_span{52u, 54u}}, text_span{54u, 55u},
	                         tok_cxx_escape_sequence{text_span{55u, 57u}}, tok_cxx_string_delim{text_span{57u, 58u}}},
	                     tok_cxx_punctuator{text_span{58u, 59u}}},
	                },
	                hl_line{
	                    60u,
	                    {tok_cxx_character{tok_cxx_char_delim{text_span{0u, 1u}},
	                                       tok_cxx_universal_character_name{text_span{1u, 7u}},
	                                       tok_cxx_char_delim{text_span{7u, 8u}}},
	                     tok_cxx_punctuator{text_span{8u, 9u}}, text_span{9u, 17u}},
	                },
	            },
	        },
	    },
	    {
	        "delimited-idents.cpp"sv,
	        R"(int caf\u{E9} = \N{GREEK SMALL LETTER ALPHA}x;)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(universal_character_name)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, text_span{3u, 4u},
	                     tok_cxx_identifier{text_span{4u, 7u}, tok_cxx_universal_character_name{text_span{7u, 13u}}},
	                     text_span{13u, 14u}, tok_cxx_punctuator{text_span{14u, 15u}}, text_span{15u, 16u},
	                     tok_cxx_identifier{tok_cxx_universal_character_name{text_span{16u, 44u}}, text_span{44u, 45u}},
	                     tok_cxx_punctuator{text_span{45u, 46u}}},
	                },
	            },
	        },
	    },
	    {
	        "splice-whitespace.cpp"sv,
	        "int ret\\ \t\n"
	        "urn;\n"
	        "\"split\\  \r\n"
	        "-string\\ \";"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(deleted_newline)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, text_span{3u, 4u},
	                     tok_cxx_keyword{text_span{4u, 7u}, tok_cxx_deleted_newline{text_span{7u, 10u}}}},
	                },
	                hl_line{
	                    11u,
	                    {tok_cxx_keyword{text_span{0u, 3u}}, tok_cxx_punctuator{text_span{3u, 4u}}},
	                },
	                hl_line{16u,
	                        {tok_cxx_string{tok_cxx_string_delim{text_span{0u, 1u}}, text_span{1u, 6u},
	                                        tok_cxx_deleted_newline{text_span{6u, 9u}}}}},
	                hl_line{
	                    27u,
	                    {tok_cxx_string{text_span{0u, 7u}, tok_cxx_escape_sequence{text_span{7u, 9u}},
	                                    tok_cxx_string_delim{text_span{9u, 10u}}},
	                     tok_cxx_punctuator{text_span{10u, 11u}}},
	                },
	            },
	        },
	    },
	    {
	        "embed-warning-contracts.cpp"sv,
	        R"(#embed <data.bin> limit(4) prefix(0x01, ) if_empty('?') clang::offset(2)
#if __has_embed("data.bin" __limit__(1)) == 1
#warning "almost there"
#endif
contract_assert(x > 0);)"sv,
	        cxx_ctx,
	        {
	            .dict{HL_CXX(local_header_name), HL_CXX(system_header_name)},
	            .lines{
	                hl_line{
	                    0u,
	                    {tok_cxx_meta{text_span{0u, 1u},
	                                  tok_cxx_meta_identifier{text_span{1u, 6u}},
	                                  text_span{6u, 7u},
	                                  tok_cxx_system_header_name{text_span{7u, 17u}},
	                                  text_span{17u, 18u},
	                                  tok_cxx_meta_identifier{text_span{18u, 23u}},
	                                  tok_cxx_punctuator{text_span{23u, 24u}},
	                                  tok_cxx_number{text_span{24u, 25u}},
	                                  tok_cxx_punctuator{text_span{25u, 26u}},
	                                  text_span{26u, 27u},
	                                  tok_cxx_meta_identifier{text_span{27u, 33u}},
	                                  tok_cxx_punctuator{text_span{33u, 34u}},
	                                  tok_cxx_number{text_span{34u, 38u}},
	                                  tok_cxx_punctuator{text_span{38u, 39u}},
	                                  text_span{39u, 40u},
	                                  tok_cxx_punctuator{text_span{40u, 41u}},
	                                  text_span{41u, 42u},
	                                  tok_cxx_meta_identifier{text_span{42u, 50u}},
	                                  tok_cxx_punctuator{text_span{50u, 51u}},
	                                  tok_cxx_character{tok_cxx_char_delim{text_span{51u, 52u}}, text_span{52u, 53u},
	                                                    tok_cxx_char_delim{text_span{53u, 54u}}},
	                                  tok_cxx_punctuator{text_span{54u, 55u}},
	                                  text_span{55u, 56u},
	                                  tok_cxx_identifier{text_span{56u, 61u}},
	                                  tok_cxx_punctuator{text_span{61u, 63u}},
	                                  tok_cxx_identifier{text_span{63u, 69u}},
	                                  tok_cxx_punctuator{text_span{69u, 70u}},
	                                  tok_cxx_number{text_span{70u, 71u}},
	                                  tok_cxx_punctuator{text_span{71u, 72u}}}}},
	                hl_line{73u,
	                        {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 3u}},
	                                      text_span{3u, 4u}, tok_cxx_identifier{text_span{4u, 15u}},
	                                      text_span{15u, 16u}, tok_cxx_local_header_name{text_span{16u, 26u}},
	                                      text_span{26u, 27u}, tok_cxx_meta_identifier{text_span{27u, 36u}},
	                                      tok_cxx_punctuator{text_span{36u, 37u}}, tok_cxx_number{text_span{37u, 38u}},
	                                      text_span{38u, 39u}, tok_cxx_punctuator{text_span{39u, 40u}},
	                                      text_span{40u, 41u}, tok_cxx_punctuator{text_span{41u, 43u}},
	                                      text_span{43u, 44u}, tok_cxx_number{text_span{44u, 45u}}}}},
	                hl_line{
	                    119u,
	                    {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 8u}}, text_span{8u, 9u},
	                                  tok_cxx_string{tok_cxx_string_delim{text_span{9u, 10u}}, text_span{10u, 22u},
	                                                 tok_cxx_string_delim{text_span{22u, 23u}}}}}},
	                hl_line{143u, {tok_cxx_meta{text_span{0u, 1u}, tok_cxx_meta_identifier{text_span{1u, 6u}}}}},
	                hl_line{
	                    150u,
	                    {tok_cxx_keyword{text_span{0u, 15u}}, tok_cxx_punctuator{text_span{15u, 16u}},
	                     tok_cxx_identifier{text_span{16u, 17u}}, text_span{17u, 18u},
	                     tok_cxx_punctuator{text_span{18u, 19u}}, text_span{19u, 20u},
	                     tok_cxx_number{text_span{20u, 21u}}, tok_cxx_punctuator{text_span{21u, 22u}},
	                     tok_cxx_punctuator{text_span{22u, 23u}}},
	                },
	            },
	        },
	    },
	    /*
	    {
	        ".cpp"sv,
	        R"()"sv,
	        cxx_ctx,
	        {},
	    },
	     */
	};

	INSTANTIATE_TEST_SUITE_P(cxx, lighter, ::testing::ValuesIn(cxx));
}  // namespace lighter::testing
