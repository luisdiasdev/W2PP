#include "ByteText.h"

#include <cstdio>

namespace content
{
namespace
{

void AppendEscape(std::string *out, unsigned char byte)
{
	char escaped[8];
	std::snprintf(escaped, sizeof(escaped), "\\u%04X", byte);
	*out += escaped;
}

} // namespace

std::string EncodeByteString(const std::string &bytes)
{
	std::string out;
	out.reserve(bytes.size());

	for (char character : bytes)
	{
		const unsigned char byte = static_cast<unsigned char>(character);

		if (character == '"')
		{
			out += "\\\"";
		}
		else if (character == '\\')
		{
			out += "\\\\";
		}
		else if (byte >= 0x20 && byte <= 0x7E)
		{
			out += character;
		}
		else
		{
			AppendEscape(&out, byte);
		}
	}

	return out;
}

std::string QuoteByteString(const std::string &bytes)
{
	return "\"" + EncodeByteString(bytes) + "\"";
}

bool DecodeByteString(const std::string &text, std::string *bytes,
	std::string *error)
{
	std::string out;
	out.reserve(text.size());

	for (std::size_t i = 0; i < text.size();)
	{
		const unsigned char byte = static_cast<unsigned char>(text[i]);

		if (byte <= 0x7F)
		{
			out += static_cast<char>(byte);
			++i;
			continue;
		}

		// A codepoint up to U+00FF is a two-byte UTF-8 sequence starting with
		// 0xC2 or 0xC3. Every longer or malformed sequence is rejected.
		if (byte != 0xC2 && byte != 0xC3)
		{
			if (error != nullptr)
				*error = "contains a character above U+00FF";

			return false;
		}

		if (i + 1 >= text.size())
		{
			if (error != nullptr)
				*error = "contains invalid UTF-8";

			return false;
		}

		const unsigned char continu = static_cast<unsigned char>(text[i + 1]);

		if ((continu & 0xC0) != 0x80)
		{
			if (error != nullptr)
				*error = "contains invalid UTF-8";

			return false;
		}

		out += static_cast<char>(((byte & 0x1F) << 6) | (continu & 0x3F));
		i += 2;
	}

	if (bytes != nullptr)
		*bytes = std::move(out);

	return true;
}

} // namespace content
