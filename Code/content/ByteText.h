/*
 * Byte-preserving pack strings.
 *
 * Every pack string is a TOML basic string in which each codepoint up to
 * U+00FF represents one legacy byte. Printable ASCII is written literally;
 * every other byte is written as a \u00XX escape. The loader rejects a
 * codepoint above U+00FF so CP949/CP1252 bytes survive the round-trip and a
 * mistyped Unicode character cannot silently change the name.
 */

#ifndef W2PP_CONTENT_BYTETEXT_H
#define W2PP_CONTENT_BYTETEXT_H

#include <string>

namespace content
{

// Appends the TOML basic-string body (no surrounding quotes) for `bytes`.
std::string EncodeByteString(const std::string &bytes);

// Quotes and encodes `bytes` as a complete TOML basic string.
std::string QuoteByteString(const std::string &bytes);

// Decodes a TOML basic-string value back to the original bytes. Returns false
// on invalid UTF-8 or a codepoint above U+00FF and fills `error`.
bool DecodeByteString(const std::string &text, std::string *bytes,
	std::string *error);

} // namespace content

#endif
