/*
 * Small strict-TOML helpers shared by the manifest and pack parsers.
 */

#ifndef W2PP_CONTENT_TOML_H
#define W2PP_CONTENT_TOML_H

#include "ByteText.h"
#include "Types.h"

#include <toml++/toml.hpp>

#include <cstdint>
#include <initializer_list>
#include <limits>
#include <string>

namespace content
{
namespace detail
{

inline bool Fail(Diagnostic *diagnostic, const std::string &pack,
	const std::string &file, const std::string &record,
	const std::string &field, const std::string &message,
	const std::string &accepted = std::string())
{
	if (diagnostic != nullptr)
	{
		diagnostic->pack = pack;
		diagnostic->file = file;
		diagnostic->record = record;
		diagnostic->field = field;
		diagnostic->message = message;
		diagnostic->accepted = accepted;
	}

	return false;
}

inline bool CheckKeys(const toml::table &table,
	std::initializer_list<const char *> allowed, const std::string &pack,
	const std::string &file, const std::string &record, Diagnostic *diagnostic)
{
	for (const auto &entry : table)
	{
		const std::string key(entry.first.str());
		bool known = false;

		for (const char *candidate : allowed)
		{
			if (key == candidate)
			{
				known = true;
				break;
			}
		}

		if (!known)
		{
			std::string accepted;

			for (const char *candidate : allowed)
			{
				if (!accepted.empty())
					accepted += ", ";

				accepted += candidate;
			}

			return Fail(diagnostic, pack, file, record, key, "unknown field",
				accepted);
		}
	}

	return true;
}

inline bool GetInt(const toml::table &table, const char *name,
	std::int64_t minimum, std::int64_t maximum, bool required,
	const std::string &pack, const std::string &file,
	const std::string &record, std::int64_t *out, Diagnostic *diagnostic,
	const char *accepted = nullptr)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
	{
		if (required)
			return Fail(diagnostic, pack, file, record, name,
				"missing required field");

		return true;
	}

	const std::optional<std::int64_t> value = node->value<std::int64_t>();

	if (!value)
	{
		return Fail(diagnostic, pack, file, record, name,
			"expected an integer", accepted == nullptr
				? std::to_string(minimum) + "-" + std::to_string(maximum)
				: accepted);
	}

	if (*value < minimum || *value > maximum)
	{
		return Fail(diagnostic, pack, file, record, name,
			"value " + std::to_string(*value) + " is outside the accepted range",
			accepted == nullptr
				? std::to_string(minimum) + "-" + std::to_string(maximum)
				: accepted);
	}

	*out = *value;
	return true;
}

inline bool GetString(const toml::table &table, const char *name,
	bool required, std::string *out, const std::string &pack,
	const std::string &file, const std::string &record,
	Diagnostic *diagnostic)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
	{
		if (required)
			return Fail(diagnostic, pack, file, record, name,
				"missing required field");

		return true;
	}

	const std::optional<std::string> value = node->value<std::string>();

	if (!value)
	{
		return Fail(diagnostic, pack, file, record, name,
			"expected a string");
	}

	*out = *value;
	return true;
}

// Reads a string and decodes it from the byte-preserving representation.
// Codepoints above U+00FF and malformed UTF-8 are diagnostics naming the field.
inline bool GetByteString(const toml::table &table, const char *name,
	bool required, std::string *out, const std::string &pack,
	const std::string &file, const std::string &record,
	Diagnostic *diagnostic)
{
	std::string encoded;

	if (!GetString(table, name, required, &encoded, pack, file, record,
			diagnostic))
		return false;

	if (table.get(name) == nullptr)
		return true;

	std::string decoded;
	std::string error;

	if (!DecodeByteString(encoded, &decoded, &error))
		return Fail(diagnostic, pack, file, record, name, error);

	*out = std::move(decoded);
	return true;
}

inline bool GetBool(const toml::table &table, const char *name,
	bool required, bool *out, const std::string &pack,
	const std::string &file, const std::string &record,
	Diagnostic *diagnostic)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
	{
		if (required)
			return Fail(diagnostic, pack, file, record, name,
				"missing required field");

		return true;
	}

	const std::optional<bool> value = node->value<bool>();

	if (!value)
	{
		return Fail(diagnostic, pack, file, record, name,
			"expected a boolean");
	}

	*out = *value;
	return true;
}

inline const toml::array *GetArray(const toml::table &table, const char *name,
	bool required, const std::string &pack, const std::string &file,
	const std::string &record, Diagnostic *diagnostic)
{
	const toml::node *node = table.get(name);

	if (node == nullptr)
	{
		if (required)
			Fail(diagnostic, pack, file, record, name,
				"missing required field");

		return nullptr;
	}

	const toml::array *array = node->as_array();

	if (array == nullptr)
	{
		Fail(diagnostic, pack, file, record, name,
			"expected an array");
		return nullptr;
	}

	return array;
}

inline bool GetIntArray(const toml::table &table, const char *name,
	std::size_t expected, std::int64_t minimum, std::int64_t maximum,
	const std::string &pack, const std::string &file,
	const std::string &record, std::int32_t *out, Diagnostic *diagnostic)
{
	const toml::array *array = GetArray(table, name, true, pack, file, record,
		diagnostic);

	if (array == nullptr)
		return false;

	if (array->size() != expected)
	{
		return Fail(diagnostic, pack, file, record, name,
			"found " + std::to_string(array->size())
				+ " values; expected " + std::to_string(expected),
			std::to_string(expected) + " values in "
				+ std::to_string(minimum) + "-" + std::to_string(maximum));
	}

	for (std::size_t i = 0; i < expected; ++i)
	{
		const std::optional<std::int64_t> value =
			(*array)[i].value<std::int64_t>();

		if (!value)
		{
			return Fail(diagnostic, pack, file, record,
				std::string(name) + "[" + std::to_string(i) + "]",
				"expected an integer");
		}

		if (*value < minimum || *value > maximum)
		{
			return Fail(diagnostic, pack, file, record,
				std::string(name) + "[" + std::to_string(i) + "]",
				"value " + std::to_string(*value)
					+ " is outside the accepted range",
				std::to_string(minimum) + "-" + std::to_string(maximum));
		}

		out[i] = static_cast<std::int32_t>(*value);
	}

	return true;
}

inline bool IsHexSha256(const std::string &text)
{
	if (text.size() != 64)
		return false;

	for (char character : text)
	{
		const bool digit = character >= '0' && character <= '9';
		const bool lower = character >= 'a' && character <= 'f';
		const bool upper = character >= 'A' && character <= 'F';

		if (!digit && !lower && !upper)
			return false;
	}

	return true;
}

} // namespace detail
} // namespace content

#endif
