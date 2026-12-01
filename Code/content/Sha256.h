/*
 * SHA-256 for content pack integrity.
 *
 * The project has no cryptography dependency for the 32-bit targets and the
 * vendored BCrypt code only implements the password hash. This is the standard
 * FIPS 180-4 SHA-256, used only to compare manifest hashes.
 */

#ifndef W2PP_CONTENT_SHA256_H
#define W2PP_CONTENT_SHA256_H

#include <cstddef>
#include <cstdint>
#include <string>

namespace content
{

std::string Sha256Hex(const void *data, std::size_t size);
std::string Sha256Hex(const std::string &text);

} // namespace content

#endif
