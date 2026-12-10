/*
 * Copyright (c) 2026 Samsung Electronics Co., Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 * http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License.
 *
 */

#pragma once

// EXTERNAL INCLUDES
#include <dali/public-api/common/dali-namespace.h>
#include <cstddef>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Translation
{
/**
 * @brief The plural rule of a catalog (the Plural-Forms header), read and evaluated like gettext.
 *
 * The arithmetic uses unsigned long like gettext, so the results match gettext on each platform.
 * The expression is read into a program for a stack of values, without recursion, so it can be
 * nested as deep as memory allows. Reading it allocates at most three times. Evaluating it
 * allocates only when the program needs more values at once than a small local buffer holds,
 * which no real rule does.
 */
class PluralRule
{
public:
  /**
   * @brief Creates gettext's default rule: nplurals=2; plural=n != 1.
   */
  PluralRule() = default;

  /**
   * @brief Reads the rule from the header of a catalog.
   *
   * Without both "nplurals=" and "plural=", or with an invalid count or
   * expression, the default rule is returned, like gettext.
   *
   * @param[in] header The header (the translation of ""), or nullptr
   * @return The rule
   */
  static PluralRule FromHeader(const char* header);

  /**
   * @brief Returns the number of plural forms (nplurals).
   *
   * @return The number of forms
   */
  unsigned long GetCount() const;

  /**
   * @brief Evaluates the rule.
   *
   * Like gettext, ?: evaluates only the operand that its condition selects,
   * and && and || evaluate their right operand only when the left one does
   * not decide the result.
   *
   * @param[in] n The quantity
   * @param[out] index The index of the plural form; it may be GetCount() or more, as with gettext
   * @return false on a division or modulo by zero that the evaluation reaches
   */
  bool Evaluate(unsigned long n, unsigned long& index) const;

private:
  /**
   * @brief The operation of an instruction, on the stack of values of the program.
   */
  enum class Operation
  {
    NUMBER,        ///< Pushes the number
    VARIABLE,      ///< Pushes n
    NOT,           ///< Replaces the top value v with !v
    MULTIPLY,      ///< Replaces the two top values a and b with a * b; likewise up to NOT_EQUAL
    DIVIDE,        ///< a / b
    MODULO,        ///< a % b
    PLUS,          ///< a + b
    MINUS,         ///< a - b
    LESS,          ///< a < b
    LESS_EQUAL,    ///< a <= b
    GREATER,       ///< a > b
    GREATER_EQUAL, ///< a >= b
    EQUAL,         ///< a == b
    NOT_EQUAL,     ///< a != b
    AND,           ///< Follows the left operand of &&: if the top value is 0, it is the result and the program goes on at the target; otherwise it is popped
    OR,            ///< Follows the left operand of ||: if the top value is not 0, it becomes the result 1 and the program goes on at the target; otherwise it is popped
    BOOLEAN,       ///< Follows the right operand of && or ||: replaces the top value v with v != 0
    BRANCH,        ///< Follows the condition of ?:, which it pops: if it is 0, the program goes on at the target, the false operand
    JUMP           ///< Follows the true operand of ?:: the program goes on at the target, past the false operand
  };

  /**
   * @brief An instruction of the program.
   */
  struct Instruction
  {
    Operation     operation;
    unsigned long number; ///< The number of a NUMBER
    std::size_t   target; ///< The position that AND, OR, BRANCH and JUMP may go on at
  };

  class Parser; ///< Reads the expression into instructions; defined in mo-catalog.cpp

  std::vector<Instruction> mInstructions;  ///< The program, in the order of evaluation; empty for the default rule
  std::size_t              mStackSize{0u}; ///< The most values that the program has on the stack at once
  unsigned long            mCount{2u};     ///< The number of plural forms (nplurals)
};

/**
 * @brief A GNU message catalog (.mo file), read without gettext.
 *
 * Accepts little- and big-endian files of major revision 0 or 1. The hash
 * table and the system-dependent strings of a minor revision are not read: a
 * minor revision needs no hash table, and a message that is only a
 * system-dependent string is not found. A message whose original or
 * translation does not lie inside the file, for example in a truncated file,
 * is left out; the other messages are used. The catalog is not used when its
 * header (the translation of "") does not lie inside the file, or when an
 * original that does not lie inside the file may be the one of the header.
 *
 * The translations are used as they are, without a check, when the header
 * gives no charset or a name of UTF-8: one that glibc takes as UTF-8, or one
 * that normalises to "utf8", such as "UTF_8". Otherwise they are converted to
 * UTF-8 with iconv, as ASCII when the name normalises to one of glibc's names
 * of ASCII, such as "us_ascii". Like gettext, a catalog whose charset iconv
 * does not know is not used, and a translation that cannot be converted is
 * left out, so the catalog does not have that message.
 */
class MoCatalog
{
public:
  /**
   * @brief The result of a lookup.
   */
  enum class Result
  {
    FOUND,     ///< The catalog has the message
    NOT_FOUND, ///< The catalog does not have the message
    FAILED     ///< The plural rule divides by zero
  };

  /**
   * @brief Reads a catalog.
   *
   * @param[in] data The contents of the .mo file
   * @return The catalog, or nullptr if the data is not a valid catalog, the header (the translation of "") or an original
   * that may be the one of the header does not lie inside the data, or the charset is neither UTF-8 nor known to iconv
   * @throws std::bad_alloc if memory runs out, also in iconv
   */
  static std::unique_ptr<MoCatalog> Create(std::vector<char> data);

  MoCatalog(const MoCatalog&)            = delete;
  MoCatalog& operator=(const MoCatalog&) = delete;

  /**
   * @brief Finds the translation of a message; of a message with plural forms, the first form.
   *
   * @param[in] msgid The message ID
   * @param[out] text The translation; set only when FOUND is returned
   * @return FOUND or NOT_FOUND
   */
  Result Find(const std::string& msgid, std::string& text) const;

  /**
   * @brief Finds the plural form of a message that the plural rule selects for @a n.
   *
   * An index of GetCount() or more selects the first form, and so does an
   * index past the last form of the message, like gettext.
   *
   * @param[in] msgid The singular message ID
   * @param[in] n The quantity
   * @param[out] text The form; set only when FOUND is returned
   * @return FOUND, NOT_FOUND, or FAILED when the plural rule divides by zero
   */
  Result FindPlural(const std::string& msgid, unsigned long n, std::string& text) const;

private:
  /**
   * @brief A message of the catalog.
   */
  struct Entry
  {
    std::string_view key;   ///< The original string up to its first NUL, so a plural message is keyed by its singular ID
    std::string_view value; ///< The whole translation, in mData or mConverted; plural forms are separated by NULs
  };

  explicit MoCatalog(std::vector<char> data);

  /**
   * @brief Validates mData and reads its entries and plural rule.
   */
  bool Load();

  /**
   * @brief Converts the translations from @a charset to UTF-8 into mConverted, leaving out those that cannot be converted.
   *
   * Translations in UTF-8 are kept as they are; every name that glibc takes as UTF-8, and every name that normalises to
   * "utf8", is taken as UTF-8 without iconv. A name that normalises to one of glibc's names of ASCII is converted as ASCII.
   *
   * @param[in] charset The charset of the header, not empty
   * @return false if @a charset is not UTF-8 and iconv does not know it
   */
  bool ConvertToUtf8(const std::string& charset);

  const Entry* FindEntry(const std::string& msgid) const;

  std::vector<char>  mData;       ///< The file contents that the entries point into
  std::vector<char>  mConverted;  ///< The translations converted to UTF-8, each followed by a NUL; empty when the catalog needs no conversion
  std::vector<Entry> mEntries;    ///< Sorted by key
  PluralRule         mPluralRule; ///< From the Plural-Forms of the header
};

/**
 * @brief Returns the catalog directory names to look in for a language, most specific first.
 *
 * Like app-core, which creates the locale of the name, a name without a
 * codeset gets ".UTF-8" before its modifier, for example "sr_RS.UTF-8@latin"
 * for "sr_RS@latin"; "C" and "POSIX" stay as they are.
 * The names are then made like gettext: every combination of the territory,
 * the codeset or its normalised form, and the modifier. Any language is
 * accepted, and a name can be empty or "..", for example for "..@x", so a
 * caller that makes a path from a name checks it first.
 *
 * @param[in] language The language
 * @return The directory names, e.g. "ko_KR.UTF-8", "ko_KR.utf8", "ko_KR", "ko.UTF-8", "ko.utf8", "ko" for "ko_KR"
 */
std::vector<std::string> GetCatalogNames(const std::string& language);

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
