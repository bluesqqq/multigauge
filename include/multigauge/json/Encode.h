#pragma once
#include <multigauge/json/Reader.h>
#include <cstddef>
#include <string>
namespace mg::json {
enum class EncodeStatus { Ok, Invalid, TooLarge, TooDeep };
/// Counts exact compact JSON bytes without a DOM copy or payload buffer.
/// Uses bounded traversal workspace; allocation failures may propagate.
EncodeStatus measure(Reader value, std::size_t& bytes, std::size_t maxBytes, std::size_t maxDepth);
/// Leaves out unchanged on validation failure. Allocates one exact-sized output
/// payload after measuring; encoding and escaping match Document::toString().
EncodeStatus encode(Reader value, std::string& out, std::size_t maxBytes, std::size_t maxDepth);
}
