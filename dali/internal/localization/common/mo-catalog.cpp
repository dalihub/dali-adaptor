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

// CLASS HEADER
#include <dali/internal/localization/common/mo-catalog.h>

// EXTERNAL INCLUDES
#include <iconv.h> // glibc on Linux, libiconv of windows-dependencies on Windows
#include <algorithm>
#include <cerrno>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <new>
#include <utility>

namespace DALI_NAMESPACE
{
namespace Internal
{
namespace Adaptor
{
namespace Translation
{
namespace
{
constexpr uint32_t MO_MAGIC               = 0x950412de;
constexpr uint64_t HEADER_SIZE            = 28u; ///< Magic, revision, count, both table offsets, hash table size and offset
constexpr uint64_t STRING_DESCRIPTOR_SIZE = 8u;  ///< Length and offset of a string
constexpr char     CHARSET_FIELD[]        = "charset=";
constexpr char     NPLURALS_FIELD[]       = "nplurals=";
constexpr char     PLURAL_FIELD[]         = "plural=";
constexpr char     DEFAULT_CODESET[]      = ".UTF-8";
constexpr char     ASCII_CHARSET[]        = "ASCII"; ///< A name of ASCII that iconv knows on every platform

/**
 * The values that the evaluation of a plural rule keeps in a local buffer; the rules of real languages need far fewer.
 */
constexpr std::size_t LOCAL_STACK_SIZE = 64u;

bool IsAsciiLetter(char character)
{
  return (character >= 'a' && character <= 'z') || (character >= 'A' && character <= 'Z');
}

bool IsAsciiDigit(char character)
{
  return character >= '0' && character <= '9';
}

/**
 * isspace() of the "C" locale, independent of the process locale.
 */
bool IsAsciiSpace(char character)
{
  return character == ' ' || character == '\t' || character == '\n' || character == '\v' || character == '\f' || character == '\r';
}

/**
 * Reads a 32-bit number stored in the given byte order; the data need not be aligned.
 */
uint32_t ReadUint32(const char* bytes, bool bigEndian)
{
  unsigned char value[4];
  std::memcpy(value, bytes, sizeof(value));
  return bigEndian ? (uint32_t(value[0]) << 24) | (uint32_t(value[1]) << 16) | (uint32_t(value[2]) << 8) | uint32_t(value[3])
                   : (uint32_t(value[3]) << 24) | (uint32_t(value[2]) << 16) | (uint32_t(value[1]) << 8) | uint32_t(value[0]);
}

/**
 * Reads a NUL-terminated string from a descriptor whose table has been checked.
 */
bool ReadString(const std::vector<char>& data, uint64_t descriptor, bool bigEndian, std::string_view& text)
{
  const char*    bytes     = data.data() + static_cast<std::size_t>(descriptor);
  const uint64_t length    = ReadUint32(bytes, bigEndian);
  const uint64_t offset    = ReadUint32(bytes + 4, bigEndian);
  const uint64_t endOffset = offset + length;
  if(endOffset >= data.size() || data[static_cast<std::size_t>(endOffset)] != '\0')
  {
    return false;
  }
  text = std::string_view(data.data() + static_cast<std::size_t>(offset), static_cast<std::size_t>(length));
  return true;
}

/**
 * Normalises a codeset like glibc's _nl_normalize_codeset(): ASCII letters and digits only,
 * letters in lower case, and "iso" in front when there is no letter. "UTF-8" becomes "utf8".
 */
std::string NormalizeCodeset(std::string_view codeset)
{
  std::string normalized;
  bool        hasLetter = false;
  for(const char character : codeset)
  {
    if(IsAsciiLetter(character))
    {
      normalized += static_cast<char>(character | 0x20); // To lower case
      hasLetter = true;
    }
    else if(IsAsciiDigit(character))
    {
      normalized += character;
    }
  }
  return hasLetter ? normalized : "iso" + normalized;
}

/**
 * Returns the charset that the header gives, read like gettext: after "charset=", up to a space, tab or newline.
 * Empty without a header or without "charset=".
 */
std::string_view GetCharset(const char* header)
{
  const char* charset = (header != nullptr) ? std::strstr(header, CHARSET_FIELD) : nullptr;
  if(charset == nullptr)
  {
    return std::string_view();
  }

  charset += sizeof(CHARSET_FIELD) - 1u;
  return std::string_view(charset, std::strcspn(charset, " \t\n"));
}

/**
 * Returns @a charset as glibc's iconv names it, like gconv_parse_code() and strip() of glibc's gconv_charset.c: without
 * trailing spaces, ',' and '/', and without the suffixes after a second '/', such as "//TRANSLIT"; with letters in upper
 * case, other characters than letters, digits and "_-.,:/" left out, and '/' added up to two. For example
 * "utf-8//translit" is "UTF-8//".
 */
std::string GetGconvName(std::string_view charset)
{
  std::string code(charset);
  while(true)
  {
    while(!code.empty() && (IsAsciiSpace(code.back()) || code.back() == ',' || code.back() == '/'))
    {
      code.pop_back();
    }
    if(std::count(code.begin(), code.end(), '/') < 2)
    {
      break;
    }
    code.erase(code.find_last_of("/,"));
  }

  std::string name;
  for(const char character : code)
  {
    if(IsAsciiLetter(character) || IsAsciiDigit(character) || std::string_view("_-.,:/").find(character) != std::string_view::npos)
    {
      name += IsAsciiLetter(character) ? static_cast<char>(character & ~0x20) : character; // To upper case
    }
  }
  name.append(2u - std::min<std::size_t>(2u, std::count(name.begin(), name.end(), '/')), '/');
  return name;
}

/**
 * Whether @a charset is UTF-8, which is used as it is, without iconv and without a check: one of glibc's names of UTF-8
 * (gconv_builtin.h), which gettext uses so, an empty name, which is the charset of the locale, UTF-8, or a name that
 * normalises to "utf8", such as "UTF_8" or "U.T.F.8", which glibc does not know. The name is tested without iconv,
 * which may know fewer names of UTF-8.
 */
bool IsUtf8Charset(std::string_view charset)
{
  constexpr std::string_view UTF8_NAMES[] = {"//", "UTF-8//", "UTF8//", "ISO-IR-193//", "OSF05010001//", "ISO-10646/UTF-8/", "ISO-10646/UTF8/"};
  const std::string          name         = GetGconvName(charset);
  return std::find(std::begin(UTF8_NAMES), std::end(UTF8_NAMES), name) != std::end(UTF8_NAMES) || NormalizeCodeset(name) == "utf8";
}

/**
 * Whether @a charset normalises to one of glibc's names of ASCII (gconv_builtin.h), such as "US-ASCII", or "us_ascii",
 * which glibc does not know.
 */
bool IsAsciiCharset(std::string_view charset)
{
  constexpr std::string_view ASCII_NAMES[] = {"ansix341968", "ansix34", "isoir6", "ansix341986", "iso646irv1991", "ascii", "iso646us", "usascii", "us", "ibm367", "cp367", "csascii", "osf00010020"};
  const std::string          name          = NormalizeCodeset(GetGconvName(charset));
  return std::find(std::begin(ASCII_NAMES), std::end(ASCII_NAMES), name) != std::end(ASCII_NAMES);
}

/**
 * Converts text from a charset to UTF-8 with iconv, which leaves the process locale alone.
 */
class Utf8Converter
{
public:
  explicit Utf8Converter(const std::string& charset)
  {
    errno       = 0;
    mDescriptor = iconv_open("UTF-8", charset.c_str());

    // Out of memory is not an unknown charset: the lookup gives up without caching the catalog as invalid.
    if(!IsValid() && errno == ENOMEM)
    {
      throw std::bad_alloc(); // LCOV_EXCL_LINE
    }
  }

  ~Utf8Converter()
  {
    if(IsValid())
    {
      iconv_close(mDescriptor);
    }
  }

  Utf8Converter(const Utf8Converter&)            = delete;
  Utf8Converter& operator=(const Utf8Converter&) = delete;

  /**
   * Whether iconv knows the charset.
   */
  bool IsValid() const
  {
    return mDescriptor != reinterpret_cast<iconv_t>(static_cast<std::intptr_t>(-1)); // iconv_open() failed
  }

  /**
   * Appends @a text, converted to UTF-8, to @a output.
   * Leaves room for the caller to append a null terminator.
   * @return false, with @a output unchanged, if the conversion fails or the result cannot fit
   */
  bool Append(std::string_view text, std::vector<char>& output)
  {
    iconv(mDescriptor, nullptr, nullptr, nullptr, nullptr); // Every text starts in the initial shift state

    char*             input     = const_cast<char*>(text.data()); // iconv() only reads the input
    std::size_t       inputLeft = text.size();
    const std::size_t start     = output.size();
    char              buffer[256]{};
    while(true)
    {
      char*             next         = buffer;
      std::size_t       outputLeft   = sizeof(buffer);
      const std::size_t result       = iconv(mDescriptor, &input, &inputLeft, &next, &outputLeft);
      const bool        complete     = result != static_cast<std::size_t>(-1);
      const std::size_t bytesWritten = sizeof(buffer) - outputLeft;
      if((!complete && (errno != E2BIG || bytesWritten == 0u)) ||
         bytesWritten >= output.max_size() - output.size())
      {
        output.resize(start);
        return false;
      }
      output.insert(output.end(), buffer, next);
      if(complete)
      {
        return true;
      }
    }
  }

private:
  iconv_t mDescriptor;
};

/**
 * The parts of a locale name, split like glibc's _nl_explode_name(): the language up to the
 * first of '_', '.' and '@'; the territory after '_' up to '.' or '@'; the codeset after '.'
 * up to '@'; the modifier after '@'.
 */
struct LocaleParts
{
  std::string_view language;
  std::string_view territory;
  std::string_view codeset;
  std::string_view modifier;
};

LocaleParts SplitLocaleName(std::string_view name)
{
  // substr() stops at the end of the name, so (npos - start) reads up to the end.
  LocaleParts parts;
  std::size_t position = name.find_first_of("_.@");
  parts.language       = name.substr(0u, position);
  if(position != std::string_view::npos && name[position] == '_')
  {
    const std::size_t end = name.find_first_of(".@", position + 1u);
    parts.territory       = name.substr(position + 1u, end - position - 1u);
    position              = end;
  }
  if(position != std::string_view::npos && name[position] == '.')
  {
    const std::size_t end = name.find('@', position + 1u);
    parts.codeset         = name.substr(position + 1u, end - position - 1u);
    position              = end;
  }
  if(position != std::string_view::npos && name[position] == '@')
  {
    parts.modifier = name.substr(position + 1u);
  }
  return parts;
}
} // unnamed namespace

/**
 * Reads a plural expression like gettext's plural.y, into instructions in the order of evaluation.
 *
 * Lowest to highest precedence: ?: (right-associative), ||, &&, == and !=, < > <= >=, + and -,
 * * / %, unary !, then n, a decimal number or a parenthesised expression. Spaces and tabs are
 * skipped; ';', a newline or the end of the string ends the expression.
 *
 * Without recursion: an operator waits on a stack until its operands are read, so the expression
 * can be nested as deep as memory allows.
 */
class PluralRule::Parser
{
public:
  explicit Parser(const char* expression)
  : mCursor(expression)
  {
  }

  /**
   * Parses the whole expression.
   * @param[out] instructions The program, set when true is returned
   * @param[out] stackSize The most values that the program has on the stack at once, set when true is returned
   * @return false on a syntax error
   */
  bool Parse(std::vector<Instruction>& instructions, std::size_t& stackSize)
  {
    // A token has a character or more, and adds at most one instruction per character and one waiting operator, so
    // neither the program nor the waiting operators outgrow the length of the expression. The program gets that at
    // once; the waiting operators, which are few in real rules, grow to it at most once.
    mLength = std::strcspn(mCursor, ";\n");
    mInstructions.reserve(mLength);
    mOperators.reserve(std::min(mLength, FEW_OPERATORS));

    bool expectOperand = true; // Otherwise an operator, ')' or the end comes next
    while(true)
    {
      Next();
      if(expectOperand)
      {
        if(mToken == Token::NUMBER || mToken == Token::VARIABLE)
        {
          AddInstruction((mToken == Token::NUMBER) ? Operation::NUMBER : Operation::VARIABLE, (mToken == Token::NUMBER) ? mNumber : 0u);
          expectOperand = false;
        }
        else if(mToken == Token::NOT || mToken == Token::OPEN)
        {
          PushOperator({mToken});
        }
        else
        {
          return false;
        }
        continue;
      }

      switch(mToken)
      {
        case Token::BINARY:
        {
          CompleteOperators(mPrecedence); // Of one precedence, the operators are left-associative
          std::size_t jump = 0u;
          if(mOperation == Operation::AND || mOperation == Operation::OR)
          {
            jump = AddInstruction(mOperation); // Decides with the left operand, or pops it
          }
          PushOperator({Token::BINARY, mOperation, mPrecedence, jump});
          expectOperand = true;
          break;
        }
        case Token::QUESTION:
        {
          // The condition has every binary operator; an enclosing ?: waits, as ?: is right-associative.
          CompleteOperators(LOWEST_PRECEDENCE);
          PushOperator({Token::QUESTION, Operation::BRANCH, 0, AddInstruction(Operation::BRANCH)});
          expectOperand = true;
          break;
        }
        case Token::COLON:
        {
          CompleteConditionals();
          if(mOperators.empty() || mOperators.back().token != Token::QUESTION)
          {
            return false;
          }
          // The true operand jumps past the false one, which starts after the jump.
          WaitingOperator&  conditional          = mOperators.back();
          const std::size_t jump                 = AddInstruction(Operation::JUMP);
          mInstructions[conditional.jump].target = mInstructions.size();
          conditional.token                      = Token::COLON;
          conditional.jump                       = jump;
          expectOperand                          = true;
          break;
        }
        case Token::CLOSE:
        {
          CompleteConditionals();
          if(mOperators.empty() || mOperators.back().token != Token::OPEN)
          {
            return false;
          }
          mOperators.pop_back();
          break;
        }
        case Token::END:
        {
          CompleteConditionals();
          if(!mOperators.empty())
          {
            return false;
          }
          instructions = std::move(mInstructions);
          stackSize    = mMostValues;
          return true;
        }
        default:
        {
          return false;
        }
      }
    }
  }

private:
  enum class Token
  {
    END,
    INVALID,
    NUMBER,
    VARIABLE,
    NOT,
    BINARY, ///< A binary operator: mOperation with mPrecedence
    QUESTION,
    COLON,
    OPEN,
    CLOSE
  };

  /**
   * An operator whose instructions wait for its operands.
   */
  struct WaitingOperator
  {
    Token       token;                        ///< NOT, BINARY, OPEN, QUESTION, or COLON once the ':' of a QUESTION is read
    Operation   operation{Operation::NUMBER}; ///< The operation of a BINARY
    int         precedence{0};                ///< The precedence of a BINARY
    std::size_t jump{0u};                     ///< The AND or OR of && or ||, the BRANCH of a QUESTION or the JUMP of a COLON
  };

  static constexpr int         LOWEST_PRECEDENCE = 1;   ///< Of ||, the binary operator that binds least
  static constexpr std::size_t FEW_OPERATORS     = 16u; ///< The waiting operators that the stack holds first

  bool Accept(char expected)
  {
    if(*mCursor == expected)
    {
      ++mCursor;
      return true;
    }
    return false;
  }

  void SetBinary(Operation operation, int precedence)
  {
    mToken      = Token::BINARY;
    mOperation  = operation;
    mPrecedence = precedence;
  }

  /**
   * Reads the next token.
   */
  void Next()
  {
    while(*mCursor == ' ' || *mCursor == '\t')
    {
      ++mCursor;
    }

    const char character = *mCursor;
    if(character == '\0' || character == ';' || character == '\n')
    {
      mToken = Token::END; // The cursor stays, so every later token is END too
      return;
    }
    ++mCursor;

    if(IsAsciiDigit(character))
    {
      unsigned long number = static_cast<unsigned long>(character - '0');
      while(IsAsciiDigit(*mCursor))
      {
        number = number * 10u + static_cast<unsigned long>(*mCursor - '0'); // Wraps on overflow, like gettext
        ++mCursor;
      }
      mToken  = Token::NUMBER;
      mNumber = number;
      return;
    }

    switch(character)
    {
      case 'n':
        mToken = Token::VARIABLE;
        break;
      case '?':
        mToken = Token::QUESTION;
        break;
      case ':':
        mToken = Token::COLON;
        break;
      case '(':
        mToken = Token::OPEN;
        break;
      case ')':
        mToken = Token::CLOSE;
        break;
      case '!':
        if(Accept('='))
        {
          SetBinary(Operation::NOT_EQUAL, 3);
        }
        else
        {
          mToken = Token::NOT;
        }
        break;
      case '=':
        if(Accept('='))
        {
          SetBinary(Operation::EQUAL, 3);
        }
        else
        {
          mToken = Token::INVALID;
        }
        break;
      case '&':
        if(Accept('&'))
        {
          SetBinary(Operation::AND, 2);
        }
        else
        {
          mToken = Token::INVALID;
        }
        break;
      case '|':
        if(Accept('|'))
        {
          SetBinary(Operation::OR, LOWEST_PRECEDENCE);
        }
        else
        {
          mToken = Token::INVALID;
        }
        break;
      case '<':
        SetBinary(Accept('=') ? Operation::LESS_EQUAL : Operation::LESS, 4);
        break;
      case '>':
        SetBinary(Accept('=') ? Operation::GREATER_EQUAL : Operation::GREATER, 4);
        break;
      case '+':
        SetBinary(Operation::PLUS, 5);
        break;
      case '-':
        SetBinary(Operation::MINUS, 5);
        break;
      case '*':
        SetBinary(Operation::MULTIPLY, 6);
        break;
      case '/':
        SetBinary(Operation::DIVIDE, 6);
        break;
      case '%':
        SetBinary(Operation::MODULO, 6);
        break;
      default:
        mToken = Token::INVALID;
        break;
    }
  }

  /**
   * Adds an instruction, and follows the number of values on the stack when the next instruction starts.
   * @return The position of the instruction
   */
  std::size_t AddInstruction(Operation operation, unsigned long number = 0u)
  {
    mInstructions.push_back({operation, number, 0u});
    if(operation == Operation::NUMBER || operation == Operation::VARIABLE)
    {
      mMostValues = std::max(mMostValues, ++mValues);
    }
    else if(operation != Operation::NOT && operation != Operation::BOOLEAN)
    {
      // A binary operation pops its right operand; AND, OR and BRANCH pop the value that they test unless they go on at
      // their target; after the JUMP comes the false operand of ?:, without the value of the true one.
      --mValues;
    }
    return mInstructions.size() - 1u;
  }

  /**
   * Adds a waiting operator.
   */
  void PushOperator(const WaitingOperator& waiting)
  {
    if(mOperators.size() == mOperators.capacity())
    {
      mOperators.reserve(mLength); // Once at most, as the length bounds the operators
    }
    mOperators.push_back(waiting);
  }

  /**
   * Adds the instructions of the waiting operators whose operands are read: every '!', and the binary operators of
   * @a minimumPrecedence or higher, down to the innermost '(' or ?:.
   */
  void CompleteOperators(int minimumPrecedence)
  {
    while(!mOperators.empty())
    {
      const WaitingOperator& waiting = mOperators.back();
      if(waiting.token == Token::NOT)
      {
        AddInstruction(Operation::NOT);
      }
      else if(waiting.token == Token::BINARY && waiting.precedence >= minimumPrecedence)
      {
        if(waiting.operation == Operation::AND || waiting.operation == Operation::OR)
        {
          AddInstruction(Operation::BOOLEAN);
          mInstructions[waiting.jump].target = mInstructions.size(); // A left operand that decides skips the right one
        }
        else
        {
          AddInstruction(waiting.operation);
        }
      }
      else
      {
        break;
      }
      mOperators.pop_back();
    }
  }

  /**
   * Completes every waiting operator down to the innermost '(' or '?': the binary operators, then each ?: whose false
   * operand ends here.
   */
  void CompleteConditionals()
  {
    CompleteOperators(LOWEST_PRECEDENCE);
    while(!mOperators.empty() && mOperators.back().token == Token::COLON)
    {
      mInstructions[mOperators.back().jump].target = mInstructions.size();
      mOperators.pop_back();
    }
  }

  const char*                  mCursor;
  std::size_t                  mLength{0u}; ///< Of the expression, up to the ';', the newline or the NUL that ends it
  Token                        mToken{Token::END};
  Operation                    mOperation{Operation::NUMBER};
  int                          mPrecedence{0};
  unsigned long                mNumber{0u};
  std::vector<Instruction>     mInstructions;
  std::vector<WaitingOperator> mOperators;      ///< The innermost last
  std::size_t                  mValues{0u};     ///< The number of values on the stack after the last instruction
  std::size_t                  mMostValues{0u}; ///< The most values on the stack at once
};

PluralRule PluralRule::FromHeader(const char* header)
{
  PluralRule rule;
  if(header == nullptr)
  {
    return rule;
  }

  // Like gettext's EXTRACT_PLURAL_EXPRESSION: both fields are searched anywhere in the header.
  const char* plural   = std::strstr(header, PLURAL_FIELD);
  const char* nplurals = std::strstr(header, NPLURALS_FIELD);
  if(plural == nullptr || nplurals == nullptr)
  {
    return rule;
  }

  nplurals += sizeof(NPLURALS_FIELD) - 1u;
  while(IsAsciiSpace(*nplurals))
  {
    ++nplurals;
  }
  if(!IsAsciiDigit(*nplurals))
  {
    return rule;
  }
  const unsigned long count = std::strtoul(nplurals, nullptr, 10);

  std::vector<Instruction> instructions;
  std::size_t              stackSize = 0u;
  Parser                   parser(plural + sizeof(PLURAL_FIELD) - 1u);
  if(!parser.Parse(instructions, stackSize))
  {
    return rule;
  }

  rule.mInstructions = std::move(instructions);
  rule.mStackSize    = stackSize;
  rule.mCount        = count;
  return rule;
}

unsigned long PluralRule::GetCount() const
{
  return mCount;
}

bool PluralRule::Evaluate(unsigned long n, unsigned long& index) const
{
  if(mInstructions.empty())
  {
    index = (n != 1u) ? 1u : 0u;
    return true;
  }

  // The values are kept in a local buffer, unless the program needs more at once.
  unsigned long              localValues[LOCAL_STACK_SIZE];
  std::vector<unsigned long> largeValues;
  unsigned long*             values = localValues;
  if(mStackSize > LOCAL_STACK_SIZE)
  {
    largeValues.resize(mStackSize);
    values = largeValues.data();
  }

  std::size_t count = 0u; // The number of values on the stack
  for(std::size_t position = 0u; position < mInstructions.size();)
  {
    const Instruction& instruction = mInstructions[position++];
    switch(instruction.operation)
    {
      case Operation::NUMBER:
      {
        values[count++] = instruction.number;
        break;
      }
      case Operation::VARIABLE:
      {
        values[count++] = n;
        break;
      }
      case Operation::NOT:
      {
        values[count - 1u] = !values[count - 1u];
        break;
      }
      case Operation::AND:
      case Operation::OR:
      {
        // Like gettext, the right operand is evaluated only when the left one does not decide.
        if((values[count - 1u] != 0u) == (instruction.operation == Operation::OR))
        {
          values[count - 1u] = (values[count - 1u] != 0u);
          position           = instruction.target;
        }
        else
        {
          --count;
        }
        break;
      }
      case Operation::BOOLEAN:
      {
        values[count - 1u] = (values[count - 1u] != 0u);
        break;
      }
      case Operation::BRANCH:
      {
        // Like gettext, only the operand that the condition selects is evaluated.
        if(values[--count] == 0u)
        {
          position = instruction.target;
        }
        break;
      }
      case Operation::JUMP:
      {
        position = instruction.target;
        break;
      }
      default:
      {
        const unsigned long right = values[--count];
        unsigned long&      left  = values[count - 1u];
        switch(instruction.operation)
        {
          case Operation::MULTIPLY:
            left = left * right;
            break;
          case Operation::DIVIDE:
          case Operation::MODULO:
            if(right == 0u)
            {
              return false; // gettext raises SIGFPE here
            }
            left = (instruction.operation == Operation::DIVIDE) ? left / right : left % right;
            break;
          case Operation::PLUS:
            left = left + right;
            break;
          case Operation::MINUS:
            left = left - right;
            break;
          case Operation::LESS:
            left = (left < right);
            break;
          case Operation::LESS_EQUAL:
            left = (left <= right);
            break;
          case Operation::GREATER:
            left = (left > right);
            break;
          case Operation::GREATER_EQUAL:
            left = (left >= right);
            break;
          case Operation::EQUAL:
            left = (left == right);
            break;
          case Operation::NOT_EQUAL:
          default:
            left = (left != right);
            break;
        }
        break;
      }
    }
  }
  index = values[0];
  return true;
}

std::unique_ptr<MoCatalog> MoCatalog::Create(std::vector<char> data)
{
  std::unique_ptr<MoCatalog> catalog(new MoCatalog(std::move(data)));
  if(!catalog->Load())
  {
    catalog.reset();
  }
  return catalog;
}

MoCatalog::MoCatalog(std::vector<char> data)
: mData(std::move(data)),
  mConverted(),
  mEntries(),
  mPluralRule()
{
}

bool MoCatalog::Load()
{
  // Only the fixed header is required, even for minor revisions.
  const uint64_t size = mData.size();
  if(size < HEADER_SIZE)
  {
    return false;
  }

  const char* bytes     = mData.data();
  const bool  bigEndian = ReadUint32(bytes, false) != MO_MAGIC;
  if(bigEndian && ReadUint32(bytes, true) != MO_MAGIC)
  {
    return false;
  }

  // Major revisions 0 and 1 are known; every revision keeps the messages in the same two tables. The hash table and the
  // system-dependent strings of a minor revision are not read, so a minor revision needs no hash table, unlike with
  // glibc, and a message that is only a system-dependent string is not found.
  const uint32_t revision = ReadUint32(bytes + 4, bigEndian);
  if((revision >> 16) > 1u)
  {
    return false;
  }

  // Validate both descriptor tables in 64 bits before using their offsets in memory.
  const uint64_t count            = ReadUint32(bytes + 8, bigEndian);
  const uint64_t originalTable    = ReadUint32(bytes + 12, bigEndian);
  const uint64_t translationTable = ReadUint32(bytes + 16, bigEndian);
  const uint64_t tableSize        = count * STRING_DESCRIPTOR_SIZE;
  if(count > mEntries.max_size() || originalTable + tableSize > size || translationTable + tableSize > size)
  {
    return false;
  }

  // A message whose original or translation does not lie inside the data, followed by a NUL, is left out, for example
  // one whose strings a truncated file has lost; gettext would read past the data. The header, whose original is "",
  // gives the charset and the plural rule, so a catalog whose header does not lie inside the data is not used: neither
  // when the translation of "" does not, nor when an original does not and no "" is found, as that original may be "".
  bool originalLost = false;
  mEntries.reserve(static_cast<std::size_t>(count));
  for(uint64_t i = 0u; i < count; ++i)
  {
    std::string_view original;
    std::string_view translation;
    if(!ReadString(mData, originalTable + STRING_DESCRIPTOR_SIZE * i, bigEndian, original))
    {
      originalLost = true;
      continue;
    }
    const std::string_view key = original.substr(0u, original.find('\0'));
    if(!ReadString(mData, translationTable + STRING_DESCRIPTOR_SIZE * i, bigEndian, translation))
    {
      if(key.empty())
      {
        return false;
      }
      continue;
    }
    mEntries.push_back({key, translation});
  }

  // msgfmt writes the messages sorted; other writers may not.
  const auto byKey = [](const Entry& lhs, const Entry& rhs)
  { return lhs.key < rhs.key; };
  if(!std::is_sorted(mEntries.begin(), mEntries.end(), byKey))
  {
    std::stable_sort(mEntries.begin(), mEntries.end(), byKey);
  }

  // The header is the translation of "", the smallest key. It is followed by a NUL, so it is a C string.
  // Like gettext, the plural rule and the charset are read from it as it is in the file. Without a charset name the
  // translations are used as they are, like gettext, which takes an empty name as the charset of the locale, UTF-8.
  const char* header = (!mEntries.empty() && mEntries.front().key.empty()) ? mEntries.front().value.data() : nullptr;
  if(header == nullptr && originalLost)
  {
    return false;
  }
  mPluralRule = PluralRule::FromHeader(header);

  const std::string_view charset = GetCharset(header);
  return charset.empty() || ConvertToUtf8(std::string(charset));
}

bool MoCatalog::ConvertToUtf8(const std::string& charset)
{
  // UTF-8 is used as it is, like gettext. Another charset is converted with iconv, every name of ASCII as "ASCII", and a
  // catalog whose charset iconv does not know has no usable translation, like with gettext.
  if(IsUtf8Charset(charset))
  {
    return true;
  }
  Utf8Converter converter(IsAsciiCharset(charset) ? std::string(ASCII_CHARSET) : charset);
  if(!converter.IsValid())
  {
    return false;
  }

  // mConverted may move while it grows, so the entries point into it once it is complete.
  constexpr std::size_t                            NOT_CONVERTED = std::string_view::npos;
  std::vector<std::pair<std::size_t, std::size_t>> ranges; // The offset and the length of each translation in mConverted
  ranges.reserve(mEntries.size());
  for(const Entry& entry : mEntries)
  {
    const std::size_t offset = mConverted.size();
    if(converter.Append(entry.value, mConverted))
    {
      ranges.emplace_back(offset, mConverted.size() - offset);
      mConverted.push_back('\0');
    }
    else
    {
      ranges.emplace_back(NOT_CONVERTED, 0u);
    }
  }
  mConverted.shrink_to_fit();

  // Like gettext, a translation that cannot be converted is not used: the catalog does not have the message.
  std::size_t kept = 0u;
  for(std::size_t i = 0u; i < mEntries.size(); ++i)
  {
    if(ranges[i].first != NOT_CONVERTED)
    {
      mEntries[kept++] = {mEntries[i].key, std::string_view(mConverted.data() + ranges[i].first, ranges[i].second)};
    }
  }
  mEntries.resize(kept);
  return true;
}

const MoCatalog::Entry* MoCatalog::FindEntry(const std::string& msgid) const
{
  const std::string_view key(msgid);
  const auto             isBefore = [](const Entry& entry, std::string_view value)
  { return entry.key < value; };
  const auto found = std::lower_bound(mEntries.begin(), mEntries.end(), key, isBefore);
  return (found != mEntries.end() && found->key == key) ? &*found : nullptr;
}

MoCatalog::Result MoCatalog::Find(const std::string& msgid, std::string& text) const
{
  const Entry* entry = FindEntry(msgid);
  if(entry == nullptr)
  {
    return Result::NOT_FOUND;
  }

  text.assign(entry->value.substr(0u, entry->value.find('\0')));
  return Result::FOUND;
}

MoCatalog::Result MoCatalog::FindPlural(const std::string& msgid, unsigned long n, std::string& text) const
{
  const Entry* entry = FindEntry(msgid);
  if(entry == nullptr)
  {
    return Result::NOT_FOUND;
  }

  unsigned long index = 0u;
  if(!mPluralRule.Evaluate(n, index))
  {
    return Result::FAILED;
  }
  if(index >= mPluralRule.GetCount())
  {
    index = 0u;
  }

  // Skip index forms; past the last form, gettext returns the first one.
  const std::string_view forms = entry->value;
  std::size_t            start = 0u;
  for(; index > 0u; --index)
  {
    const std::size_t end = forms.find('\0', start);
    if(end == std::string_view::npos)
    {
      start = 0u;
      break;
    }
    start = end + 1u;
  }

  const std::string_view form = forms.substr(start);
  text.assign(form.substr(0u, form.find('\0')));
  return Result::FOUND;
}

std::vector<std::string> GetCatalogNames(const std::string& language)
{
  // Like app-core, which first creates the locale of a name without a codeset with ".UTF-8" before its modifier, so that
  // "sr_RS@latin" is searched as "sr_RS.UTF-8@latin". "C" and "POSIX" stay as they are.
  std::string name(language);
  if(language.find('.') == std::string::npos && language != "C" && language != "POSIX")
  {
    name.insert(std::min(language.find('@'), language.size()), DEFAULT_CODESET);
  }
  const LocaleParts parts = SplitLocaleName(name);

  // Like glibc's _nl_make_l10nflist(): every combination of the parts, most specific first,
  // never with both the codeset and its normalised form.
  constexpr int     WITH_NORMALIZED_CODESET = 1;
  constexpr int     WITH_CODESET            = 2;
  constexpr int     WITH_TERRITORY          = 4;
  constexpr int     WITH_MODIFIER           = 8;
  const std::string normalizedCodeset       = NormalizeCodeset(parts.codeset);
  int               mask                    = 0;
  if(!parts.territory.empty())
  {
    mask |= WITH_TERRITORY;
  }
  if(!parts.codeset.empty())
  {
    mask |= (normalizedCodeset != parts.codeset) ? (WITH_CODESET | WITH_NORMALIZED_CODESET) : WITH_CODESET;
  }
  if(!parts.modifier.empty())
  {
    mask |= WITH_MODIFIER;
  }

  std::vector<std::string> names;
  for(int combination = mask; combination >= 0; --combination)
  {
    if((combination & ~mask) != 0 || ((combination & WITH_CODESET) != 0 && (combination & WITH_NORMALIZED_CODESET) != 0))
    {
      continue;
    }

    std::string candidate(parts.language);
    if(combination & WITH_TERRITORY)
    {
      candidate += '_';
      candidate += parts.territory;
    }
    if(combination & WITH_CODESET)
    {
      candidate += '.';
      candidate += parts.codeset;
    }
    if(combination & WITH_NORMALIZED_CODESET)
    {
      candidate += '.';
      candidate += normalizedCodeset;
    }
    if(combination & WITH_MODIFIER)
    {
      candidate += '@';
      candidate += parts.modifier;
    }
    names.push_back(std::move(candidate));
  }
  return names;
}

} // namespace Translation
} // namespace Adaptor
} // namespace Internal
} // namespace DALI_NAMESPACE
