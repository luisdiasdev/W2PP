/*
 * Byte-preserving string encoding tests.
 */

#include <catch2/catch_test_macros.hpp>

#include <toml++/toml.hpp>

#include <string>

#include "content/ByteText.h"

namespace
{

bool RoundTrip(const std::string &bytes, std::string *encoded = nullptr)
{
	const std::string text = content::EncodeByteString(bytes);

	if (encoded != nullptr)
		*encoded = text;

	// The serializer emits a TOML basic-string body; parse it the same way a
	// real pack load does before decoding the codepoints back to bytes.
	const toml::table parsed = toml::parse("value = \"" + text + "\"");
	const std::string utf8 = parsed["value"].value<std::string>().value();

	std::string decoded;
	std::string error;

	return content::DecodeByteString(utf8, &decoded, &error)
		&& decoded == bytes;
}

} // namespace

TEST_CASE("byte text round-trips CP949 and CP1252 bytes", "[content][bytetext]")
{
	// CP949 for a Korean name and CP1252 for a Latin-1 name.
	const std::string cp949 = { '\xB0', '\xA1', '\xB3', '\xE7' };
	const std::string cp1252 = { 0x4A, 0x6F, static_cast<char>(0xE3), 0x6F };

	REQUIRE(RoundTrip(cp949));
	REQUIRE(RoundTrip(cp1252));
	REQUIRE(RoundTrip(std::string("Plain ASCII")));
	REQUIRE(RoundTrip(std::string("\x00\x01\x1F\x7F", 4)));
}

TEST_CASE("the serializer escapes every non-printable byte",
	"[content][bytetext]")
{
	std::string encoded;
	REQUIRE(RoundTrip(std::string("\xE9"), &encoded));
	REQUIRE(encoded == "\\u00E9");

	std::string control;
	REQUIRE(RoundTrip(std::string("\x7F\x1F", 2), &control));
	REQUIRE(control == "\\u007F\\u001F");
}

TEST_CASE("printable ASCII stays readable", "[content][bytetext]")
{
	std::string encoded;
	REQUIRE(RoundTrip(std::string("Sword of Fire"), &encoded));
	REQUIRE(encoded == "Sword of Fire");
	REQUIRE(encoded.find("\\u") == std::string::npos);

	REQUIRE(content::QuoteByteString("Sword") == "\"Sword\"");
}

TEST_CASE("a codepoint above U+00FF is rejected", "[content][bytetext]")
{
	std::string decoded;
	std::string error;

	// U+AC00 in UTF-8.
	const std::string korean = "\xEA\xB0\x80";
	REQUIRE_FALSE(content::DecodeByteString(korean, &decoded, &error));
	REQUIRE(error.find("U+00FF") != std::string::npos);

	REQUIRE_FALSE(content::DecodeByteString("\xC4\x80", &decoded, &error));
	REQUIRE(content::DecodeByteString(std::string("\xC3\xA9", 2), &decoded,
		&error));
	REQUIRE(decoded == std::string(1, static_cast<char>(0xE9)));
}
