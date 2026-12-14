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
 */

// CLASS HEADER
#include <dali/internal/adaptor-framework/common/file-stream-impl.h>

// EXTERNAL INCLUDES
#include <cstring>
#include <fstream>
#include <iostream>
#include <limits>
#include <memory>
#include <streambuf>

#include <dali/integration-api/debug.h>

// INTERNAL INCLUDES
#include <dali/internal/system/common/system-error-print.h>

#include <third-party/windows-platform/Win32File/CustomFile.h>

namespace DALI_NAMESPACE
{
namespace
{
/// Extends std::filebuf so that rdbuf()->in_avail() reports remaining readable bytes on Windows
class WindowsFileBuffer final : public std::filebuf
{
public:
  WindowsFileBuffer* Open(const std::string& fileName, std::ios_base::openmode mode)
  {
    mOpenMode = mode;
    return static_cast<WindowsFileBuffer*>(open(fileName, mode));
  }

protected:
  std::streamsize showmanyc() override
  {
    if(!is_open() || !(mOpenMode & std::ios_base::in))
    {
      return 0;
    }

    const pos_type currentPos = seekoff(0, std::ios_base::cur, std::ios_base::in);
    if(currentPos == pos_type(off_type(-1)))
    {
      return 0;
    }

    const pos_type endPos = seekoff(0, std::ios_base::end, std::ios_base::in);
    if(seekpos(currentPos, std::ios_base::in) == pos_type(off_type(-1)))
    {
      return 0;
    }

    const off_type currentOffset = static_cast<off_type>(currentPos);
    const off_type endOffset     = static_cast<off_type>(endPos);
    if(endPos == pos_type(off_type(-1)) || endOffset <= currentOffset)
    {
      return 0;
    }

    if(mOpenMode & std::ios_base::binary)
    {
      return static_cast<std::streamsize>(endOffset - currentOffset);
    }

    // In text mode on Windows, CRLF translation means physical byte count can exceed
    // extractable character count; return a conservative lower bound of 1 when non-empty.
    return 1;
  }

private:
  std::ios_base::openmode mOpenMode{};
};

/// Extends std::streambuf so that we can use caller-supplied memory buffers on Windows
class WindowsMemoryStreamBuffer final : public std::streambuf
{
public:
  WindowsMemoryStreamBuffer(char* buffer, size_t length, uint8_t mode)
  : mBegin(buffer),
    mEnd(buffer + length)
  {
    const bool canWrite = (mode & (Dali::FileStream::WRITE | Dali::FileStream::APPEND)) != 0u;
    const bool canRead  = ((mode & Dali::FileStream::READ) != 0u) || !canWrite;

    if(canRead)
    {
      setg(mBegin, mBegin, mEnd);
    }
    if(canWrite)
    {
      setp(mBegin, mEnd);
    }
  }

protected:
  pos_type seekoff(off_type off, std::ios_base::seekdir dir, std::ios_base::openmode which = std::ios_base::in | std::ios_base::out) override
  {
    const off_type totalSize = static_cast<off_type>(mEnd - mBegin);
    pos_type       result    = pos_type(off_type(-1));

    if((which & std::ios_base::in) && eback() != nullptr)
    {
      off_type newInPos = -1;
      if(dir == std::ios_base::beg)
      {
        newInPos = off;
      }
      else if(dir == std::ios_base::cur)
      {
        if(which & std::ios_base::out)
        {
          return pos_type(off_type(-1));
        }
        newInPos = static_cast<off_type>(gptr() - mBegin) + off;
      }
      else if(dir == std::ios_base::end)
      {
        newInPos = totalSize + off;
      }

      if(newInPos < 0 || newInPos > totalSize)
      {
        return pos_type(off_type(-1));
      }

      setg(mBegin, mBegin + newInPos, mEnd);
      result = pos_type(newInPos);
    }

    if((which & std::ios_base::out) && pbase() != nullptr)
    {
      off_type newOutPos = -1;
      if(dir == std::ios_base::beg)
      {
        newOutPos = off;
      }
      else if(dir == std::ios_base::cur)
      {
        newOutPos = static_cast<off_type>(pptr() - mBegin) + off;
      }
      else if(dir == std::ios_base::end)
      {
        newOutPos = totalSize + off;
      }

      if(newOutPos < 0 || newOutPos > totalSize)
      {
        return pos_type(off_type(-1));
      }

      setp(mBegin, mEnd);
      AdvancePutPointer(newOutPos);
      result = pos_type(newOutPos);
    }

    return result;
  }

  pos_type seekpos(pos_type pos, std::ios_base::openmode which = std::ios_base::in | std::ios_base::out) override
  {
    return seekoff(off_type(pos), std::ios_base::beg, which);
  }

private:
  void AdvancePutPointer(off_type count)
  {
    constexpr off_type maxStep = static_cast<off_type>(std::numeric_limits<int>::max());
    while(count > maxStep)
    {
      pbump(std::numeric_limits<int>::max());
      count -= maxStep;
    }
    if(count > 0)
    {
      pbump(static_cast<int>(count));
    }
  }

  char* mBegin{nullptr};
  char* mEnd{nullptr};
};
} // unnamed namespace

struct FileStream::Impl::PlatformSpecificImpl
{
  ~PlatformSpecificImpl()
  {
    mReadFileStream.reset();
    if(mReadFileBuffer && mReadFileBuffer->is_open())
    {
      mReadFileBuffer->close();
    }
    mReadFileBuffer.reset();

    mMemoryStream.reset();
    mMemoryStreamBuffer.reset();
  }

  std::unique_ptr<WindowsFileBuffer>         mReadFileBuffer;
  std::unique_ptr<std::iostream>             mReadFileStream;
  std::unique_ptr<WindowsMemoryStreamBuffer> mMemoryStreamBuffer;
  std::unique_ptr<std::iostream>             mMemoryStream;
};

FileStream::Impl::Impl(const std::string& filename, uint8_t mode)
: mFileName(filename),
  mMode(mode),
  mBuffer(nullptr),
  mDataSize(0),
  mFile(nullptr),
  mPlatformSpecificImpl(new PlatformSpecificImpl)
{
  DALI_ASSERT_DEBUG(!filename.empty() && "Can't open a empty filename.");
  DALI_ASSERT_DEBUG(mode != 0 && "No mode is undefined behaviour");
}

FileStream::Impl::Impl(uint8_t* buffer, size_t dataSize, uint8_t mode)
: mMode(mode),
  mBuffer(buffer),
  mDataSize(dataSize),
  mFile(nullptr),
  mPlatformSpecificImpl(new PlatformSpecificImpl)
{
  DALI_ASSERT_DEBUG(buffer != 0 && "Can't open file on null buffer.");
  DALI_ASSERT_DEBUG(dataSize > 0 && "Pointless to open file on empty buffer.");
  DALI_ASSERT_DEBUG(mode != 0 && "No mode is undefined behaviour.");
}

FileStream::Impl::Impl(Dali::Vector<uint8_t>& vector, size_t dataSize, uint8_t mode)
: mMode(mode),
  mBuffer(nullptr),
  mDataSize(dataSize),
  mFile(nullptr),
  mPlatformSpecificImpl(new PlatformSpecificImpl)
{
  // Resize the buffer to ensure any null that gets written by
  // fmemopen is written past the end of any data that is written to the buffer.
  // (Workaround for a bug in Ubuntu that overwrites null to the last byte of the
  // data block regardless of whether binary mode was specified. Tizen doesn't write
  // null if binary mode is specified).

  ++mDataSize;
  vector.Resize(mDataSize);
  mBuffer = &vector[0];

  DALI_ASSERT_DEBUG(mBuffer != nullptr && "Can't open file on null buffer.");
  DALI_ASSERT_DEBUG(dataSize > 0 && "Pointless to open file on empty buffer.");
  DALI_ASSERT_DEBUG(mode != 0 && "No mode is undefined behaviour.");
}

FileStream::Impl::~Impl()
{
  if(mFile)
  {
    const int closeFailed = CustomFile::FClose(mFile);
    if(closeFailed)
    {
      DALI_LOG_ERROR("File close failed.\n");
      DALI_PRINT_SYSTEM_ERROR_LOG();
    }

    mFile = nullptr;
  }

  if(mFileStream.is_open())
  {
    mFileStream.close();
  }

  delete mPlatformSpecificImpl;
  mPlatformSpecificImpl = nullptr;
}

std::iostream& FileStream::Impl::GetStream()
{
  if(mFile)
  {
    // return empty stream if FILE stream is open to avoid simultaneous access to the same file
    mFileStream.setstate(std::ios::failbit);
    return mFileStream;
  }

  if(mFileStream.is_open())
  {
    return mFileStream;
  }

  if(mPlatformSpecificImpl->mReadFileStream)
  {
    return *mPlatformSpecificImpl->mReadFileStream;
  }

  if(mPlatformSpecificImpl->mMemoryStream)
  {
    return *mPlatformSpecificImpl->mMemoryStream;
  }

  std::ios_base::openmode openMode{};

  if(mMode & Dali::FileStream::APPEND)
  {
    openMode |= (std::ios::out | std::ios::app);
  }
  else if(mMode & Dali::FileStream::WRITE)
  {
    openMode |= (std::ios::out | std::ios::ate);
  }

  if((mMode & Dali::FileStream::READ) || !(mMode & (Dali::FileStream::WRITE | Dali::FileStream::APPEND)))
  {
    openMode |= std::ios::in;
  }

  if(mMode & Dali::FileStream::BINARY)
  {
    openMode |= std::ios::binary;
  }

  if(!mFileName.empty())
  {
    if(!(mMode & Dali::FileStream::WRITE) && !(mMode & Dali::FileStream::APPEND))
    {
      // On Windows (MSVC STL), std::fstream's basic_filebuf does not override showmanyc() and keeps
      // its internal get area empty before the first read, so mFileStream.rdbuf()->in_avail() always
      // returns 0 right after open(). Use WindowsFileBuffer so in_avail() reports readable data.
      auto fileBuffer = std::make_unique<WindowsFileBuffer>();
      if(!fileBuffer->Open(mFileName, openMode))
      {
        DALI_LOG_ERROR("stream open failed for: \"%s\", in mode: \"%d\".\n", mFileName.c_str(), static_cast<int>(openMode));
        DALI_PRINT_SYSTEM_ERROR_LOG();
        mFileStream.setstate(std::ios::failbit);
        return mFileStream;
      }
      mPlatformSpecificImpl->mReadFileBuffer = std::move(fileBuffer);
      mPlatformSpecificImpl->mReadFileStream = std::make_unique<std::iostream>(mPlatformSpecificImpl->mReadFileBuffer.get());
      return *mPlatformSpecificImpl->mReadFileStream;
    }

    mFileStream.open(mFileName, openMode);
    if(!mFileStream.is_open())
    {
      DALI_LOG_ERROR("stream open failed for: \"%s\", in mode: \"%d\".\n", mFileName.c_str(), static_cast<int>(openMode));
      DALI_PRINT_SYSTEM_ERROR_LOG();
    }
    return mFileStream;
  }
  else if(mBuffer)
  {
    // On Windows (MSVC STL), calling mBufferStream.rdbuf()->pubsetbuf(...) has no effect.
    // When we use this, calling mBufferStream.rdbuf()->in_avail() always returns 0.
    mPlatformSpecificImpl->mMemoryStreamBuffer = std::make_unique<WindowsMemoryStreamBuffer>(reinterpret_cast<char*>(mBuffer), mDataSize, mMode);
    mPlatformSpecificImpl->mMemoryStream       = std::make_unique<std::iostream>(mPlatformSpecificImpl->mMemoryStreamBuffer.get());
    if(mDataSize == 0u)
    {
      DALI_LOG_ERROR("File open failed for memory buffer at location: \"%p\", of size: \"%u\", in mode: \"%d\".\n",
                     static_cast<void*>(mBuffer),
                     static_cast<unsigned>(mDataSize),
                     static_cast<int>(openMode));
      DALI_PRINT_SYSTEM_ERROR_LOG();
      mPlatformSpecificImpl->mMemoryStream->setstate(std::ios::failbit);
    }
    return *mPlatformSpecificImpl->mMemoryStream;
  }

  mBufferStream.setstate(std::ios::failbit);
  return mBufferStream;
}

FILE* FileStream::Impl::GetFile()
{
  if(mFileStream.is_open() || mPlatformSpecificImpl->mReadFileStream || mPlatformSpecificImpl->mMemoryStream)
  {
    // return empty FILE stream if the stream is open to avoid simultaneous access to the same file
    return nullptr;
  }

  if(mFile)
  {
    return mFile;
  }

  char openMode[16] = {0};
  int  i            = 0;

  if(mMode & Dali::FileStream::APPEND)
  {
    openMode[i++] = 'a';
  }
  else if(mMode & Dali::FileStream::WRITE)
  {
    openMode[i++] = 'w';
  }
  else
  {
    openMode[i++] = 'r';
  }

  if(mMode & Dali::FileStream::BINARY)
  {
    openMode[i++] = 'b';
  }

  openMode[i++] = 0;

  if(!mFileName.empty())
  {
    mFile = CustomFile::FOpen(mFileName.c_str(), openMode);
    if(!mFile)
    {
      DALI_LOG_ERROR("file open failed for: \"%s\", in mode: \"%s\".\n", mFileName.c_str(), openMode);
      DALI_PRINT_SYSTEM_ERROR_LOG();
    }
  }
  else if(mBuffer)
  {
    mFile = fmemopen(mBuffer, mDataSize, openMode);
    if(!mFile)
    {
      DALI_LOG_ERROR("File open failed for memory buffer at location: \"%p\", of size: \"%u\", in mode: \"%s\".\n",
                     static_cast<void*>(mBuffer),
                     static_cast<unsigned>(mDataSize),
                     openMode);
      DALI_PRINT_SYSTEM_ERROR_LOG();
    }
  }

  return mFile;
}

} //namespace DALI_NAMESPACE
