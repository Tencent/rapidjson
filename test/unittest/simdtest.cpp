// Tencent is pleased to support the open source community by making RapidJSON available.
// 
// Copyright (C) 2015 THL A29 Limited, a Tencent company, and Milo Yip.
//
// Licensed under the MIT License (the "License"); you may not use this file except
// in compliance with the License. You may obtain a copy of the License at
//
// http://opensource.org/licenses/MIT
//
// Unless required by applicable law or agreed to in writing, software distributed 
// under the License is distributed on an "AS IS" BASIS, WITHOUT WARRANTIES OR 
// CONDITIONS OF ANY KIND, either express or implied. See the License for the 
// specific language governing permissions and limitations under the License.

// Since Travis CI installs old Valgrind 3.7.0, which fails with some SSE4.2
// The unit tests prefix with SIMD should be skipped by Valgrind test

// __SSE2__ and __SSE4_2__ are recognized by gcc, clang, and the Intel compiler.
// We use -march=native with gmake to enable -msse2 and -msse4.2, if supported.
#if defined(__SSE4_2__)
#  define RAPIDJSON_SSE42
#elif defined(__SSE2__)
#  define RAPIDJSON_SSE2
#elif defined(__ARM_NEON)
#  define RAPIDJSON_NEON
#endif

#define RAPIDJSON_NAMESPACE rapidjson_simd

#include "unittest.h"

#include "rapidjson/reader.h"
#include "rapidjson/writer.h"

#ifdef __GNUC__
RAPIDJSON_DIAG_PUSH
RAPIDJSON_DIAG_OFF(effc++)
#endif

using namespace rapidjson_simd;

#ifdef RAPIDJSON_SSE2
#define SIMD_SUFFIX(name) name##_SSE2
#elif defined(RAPIDJSON_SSE42)
#define SIMD_SUFFIX(name) name##_SSE42
#elif defined(RAPIDJSON_NEON)
#define SIMD_SUFFIX(name) name##_NEON
#else
#define SIMD_SUFFIX(name) name
#endif

#define SIMD_SIZE_ALIGN(n) ((size_t(n) + 15) & ~size_t(15))

template <typename StreamType>
void TestSkipWhitespace() {
    for (size_t step = 1; step < 32; step++) {
        char buffer[SIMD_SIZE_ALIGN(1025)];
        for (size_t i = 0; i < 1024; i++)
            buffer[i] = " \t\r\n"[i % 4];
        for (size_t i = 0; i < 1024; i += step)
            buffer[i] = 'X';
        buffer[1024] = '\0';

        StreamType s(buffer);
        size_t i = 0;
        for (;;) {
            SkipWhitespace(s);
            if (s.Peek() == '\0')
                break;
            EXPECT_EQ(i, s.Tell());
            EXPECT_EQ('X', s.Take());
            i += step;
        }
    }
}

TEST(SIMD, SIMD_SUFFIX(SkipWhitespace)) {
    TestSkipWhitespace<StringStream>();
    TestSkipWhitespace<InsituStringStream>();
}

TEST(SIMD, SIMD_SUFFIX(SkipWhitespace_EncodedMemoryStream)) {
    for (size_t step = 1; step < 32; step++) {
        char buffer[SIMD_SIZE_ALIGN(1024)];
        for (size_t i = 0; i < 1024; i++)
            buffer[i] = " \t\r\n"[i % 4];
        for (size_t i = 0; i < 1024; i += step)
            buffer[i] = 'X';

        MemoryStream ms(buffer, 1024);
        EncodedInputStream<UTF8<>, MemoryStream> s(ms);
        for (;;) {
            SkipWhitespace(s);
            if (s.Peek() == '\0')
                break;
            //EXPECT_EQ(i, s.Tell());
            EXPECT_EQ('X', s.Take());
        }
    }
}

struct ScanCopyUnescapedStringHandler : BaseReaderHandler<UTF8<>, ScanCopyUnescapedStringHandler> {
    bool String(const char* str, size_t length, bool) {
        memcpy(buffer, str, length + 1);
        return true;
    }
    char buffer[1024 + 5 + 32];
};

template <unsigned parseFlags, typename StreamType>
void TestScanCopyUnescapedString() {
    char buffer[SIMD_SIZE_ALIGN(1024u + 5 + 32)];
    char backup[SIMD_SIZE_ALIGN(1024u + 5 + 32)];

    // Test "ABCDABCD...\\"
    for (size_t offset = 0; offset < 32; offset++) {
        for (size_t step = 0; step < 1024; step++) {
            char* json = buffer + offset;
            char *p = json;
            *p++ = '\"';
            for (size_t i = 0; i < step; i++)
                *p++ = "ABCD"[i % 4];
            *p++ = '\\';
            *p++ = '\\';
            *p++ = '\"';
            *p++ = '\0';
            strcpy(backup, json); // insitu parsing will overwrite buffer, so need to backup first

            StreamType s(json);
            Reader reader;
            ScanCopyUnescapedStringHandler h;
            reader.Parse<parseFlags>(s, h);
            EXPECT_TRUE(memcmp(h.buffer, backup + 1, step) == 0);
            EXPECT_EQ('\\', h.buffer[step]);    // escaped
            EXPECT_EQ('\0', h.buffer[step + 1]);
        }
    }

    // Test "\\ABCDABCD..."
    for (size_t offset = 0; offset < 32; offset++) {
        for (size_t step = 0; step < 1024; step++) {
            char* json = buffer + offset;
            char *p = json;
            *p++ = '\"';
            *p++ = '\\';
            *p++ = '\\';
            for (size_t i = 0; i < step; i++)
                *p++ = "ABCD"[i % 4];
            *p++ = '\"';
            *p++ = '\0';
            strcpy(backup, json); // insitu parsing will overwrite buffer, so need to backup first

            StreamType s(json);
            Reader reader;
            ScanCopyUnescapedStringHandler h;
            reader.Parse<parseFlags>(s, h);
            EXPECT_TRUE(memcmp(h.buffer + 1, backup + 3, step) == 0);
            EXPECT_EQ('\\', h.buffer[0]);    // escaped
            EXPECT_EQ('\0', h.buffer[step + 1]);
        }
    }
}

TEST(SIMD, SIMD_SUFFIX(ScanCopyUnescapedString)) {
    TestScanCopyUnescapedString<kParseDefaultFlags, StringStream>();
    TestScanCopyUnescapedString<kParseInsituFlag, InsituStringStream>();
}

TEST(SIMD, SIMD_SUFFIX(ScanWriteUnescapedString)) {
    char buffer[SIMD_SIZE_ALIGN(2048 + 1 + 32)];
    for (size_t offset = 0; offset < 32; offset++) {
        for (size_t step = 0; step < 1024; step++) {
            char* s = buffer + offset;
            char* p = s;
            for (size_t i = 0; i < step; i++)
                *p++ = "ABCD"[i % 4];
            char escape = "\0\n\\\""[step % 4];
            *p++ = escape;
            for (size_t i = 0; i < step; i++)
                *p++ = "ABCD"[i % 4];

            StringBuffer sb;
            Writer<StringBuffer> writer(sb);
            writer.String(s, SizeType(step * 2 + 1));
            const char* q = sb.GetString();
            EXPECT_EQ('\"', *q++);
            for (size_t i = 0; i < step; i++)
                EXPECT_EQ("ABCD"[i % 4], *q++);
            if (escape == '\0') {
                EXPECT_EQ('\\', *q++);
                EXPECT_EQ('u', *q++);
                EXPECT_EQ('0', *q++);
                EXPECT_EQ('0', *q++);
                EXPECT_EQ('0', *q++);
                EXPECT_EQ('0', *q++);
            }
            else if (escape == '\n') {
                EXPECT_EQ('\\', *q++);
                EXPECT_EQ('n', *q++);
            }
            else if (escape == '\\') {
                EXPECT_EQ('\\', *q++);
                EXPECT_EQ('\\', *q++);
            }
            else if (escape == '\"') {
                EXPECT_EQ('\\', *q++);
                EXPECT_EQ('\"', *q++);
            }
            for (size_t i = 0; i < step; i++)
                EXPECT_EQ("ABCD"[i % 4], *q++);
            EXPECT_EQ('\"', *q++);
            EXPECT_EQ('\0', *q++);
        }
    }
}

#ifdef RAPIDJSON_SIMD
class ScanWriteTestWriter : public Writer<StringBuffer> {
public:
    explicit ScanWriteTestWriter(StringBuffer& os) : Writer<StringBuffer>(os) {}
    bool ScanWrite(StringStream& is, size_t length) {
        return ScanWriteUnescapedString(is, length);
    }
};

TEST(SIMD, SIMD_SUFFIX(ScanWriteUnescapedString_UTF8)) {
    if (kWriteDefaultFlags & kWriteValidateEncodingFlag)
        return;

    char buffer[SIMD_SIZE_ALIGN(128 + 32)];
    for (size_t i = 0; i < sizeof(buffer); i++) {
        static const unsigned char kUtf8[3] = { 0xE4, 0xB8, 0xAD }; // U+4E2D
        buffer[i] = static_cast<char>(kUtf8[i % 3]);
    }

    // Unaligned UTF-8 bytes (0x80..0xFF) must not abort SIMD scanning on signed-char platforms.
    const size_t lengths[] = { 1, 15, 16, 17, 31, 32, 33, 48, 64, 65 };
    for (size_t offset = 0; offset < 32; offset++) {
        for (size_t li = 0; li < sizeof(lengths) / sizeof(lengths[0]); li++) {
            size_t len = lengths[li];
            const char* s = buffer + offset;
            StringBuffer sb;
            sb.Reserve(2 + len * 6);
            ScanWriteTestWriter writer(sb);
            StringStream is(s);
            bool hasMore = writer.ScanWrite(is, len);
            EXPECT_FALSE(hasMore) << "offset=" << offset << " len=" << len;
            EXPECT_EQ(len, is.Tell()) << "offset=" << offset << " len=" << len;
            EXPECT_EQ(len, sb.GetSize()) << "offset=" << offset << " len=" << len;
            EXPECT_EQ(0, memcmp(sb.GetString(), s, len)) << "offset=" << offset << " len=" << len;
        }
    }

    // Verify stopping at exact escape position inside unaligned UTF-8 strings across all lanes.
    const char escapes[] = { '\0', '\x1F', '\"', '\\' };
    for (size_t offset = 0; offset < 16; offset += 5) {
        for (size_t ei = 0; ei < sizeof(escapes); ei++) {
            for (size_t escPos = 0; escPos < 65; escPos++) {
                char work[SIMD_SIZE_ALIGN(96 + 32)];
                memcpy(work, buffer, 96 + 32);
                char* s = work + offset;
                s[escPos] = escapes[ei];
                const size_t len = 65;

                StringBuffer sb;
                sb.Reserve(2 + len * 6);
                ScanWriteTestWriter writer(sb);
                StringStream is(s);
                bool hasMore = writer.ScanWrite(is, len);
                EXPECT_TRUE(hasMore);
                EXPECT_EQ(escPos, is.Tell());
                EXPECT_EQ(escPos, sb.GetSize());
                if (escPos > 0) {
                    EXPECT_EQ(0, memcmp(sb.GetString(), s, escPos));
                }
            }
        }
    }
}
#endif // RAPIDJSON_SIMD

TEST(SIMD, SIMD_SUFFIX(ScanWriteUnescapedString_AllBytes)) {
    static const char hexDigits[16] = { '0','1','2','3','4','5','6','7','8','9','A','B','C','D','E','F' };
    char buffer[SIMD_SIZE_ALIGN(256 + 64)];
    char expected[256 * 6 + 3];

    // Test every byte value 0x00..0xFF at every alignment 0..31 inside a contiguous 256-byte string.
    for (size_t offset = 0; offset < 32; offset++) {
        char* s = buffer + offset;
        for (unsigned b = 0; b < 256; b++)
            s[b] = static_cast<char>(b);

        StringBuffer sb;
        Writer<StringBuffer> writer(sb);
        writer.String(s, 256);

        char* ep = expected;
        *ep++ = '\"';
        for (unsigned b = 0; b < 256; b++) {
            if (b == '\"') { *ep++ = '\\'; *ep++ = '\"'; }
            else if (b == '\\') { *ep++ = '\\'; *ep++ = '\\'; }
            else if (b == '\b') { *ep++ = '\\'; *ep++ = 'b'; }
            else if (b == '\f') { *ep++ = '\\'; *ep++ = 'f'; }
            else if (b == '\n') { *ep++ = '\\'; *ep++ = 'n'; }
            else if (b == '\r') { *ep++ = '\\'; *ep++ = 'r'; }
            else if (b == '\t') { *ep++ = '\\'; *ep++ = 't'; }
            else if (b < 0x20) {
                *ep++ = '\\';
                *ep++ = 'u';
                *ep++ = '0';
                *ep++ = '0';
                *ep++ = hexDigits[b >> 4];
                *ep++ = hexDigits[b & 0xF];
            }
            else {
                *ep++ = static_cast<char>(b);
            }
        }
        *ep++ = '\"';
        const size_t expLen = static_cast<size_t>(ep - expected);

        EXPECT_EQ(expLen, sb.GetSize());
        EXPECT_EQ(0, memcmp(expected, sb.GetString(), expLen));
    }

    // Also test each byte value 0x00..0xFF at boundary positions (lane 0, 15, 16, 31, 32, 48, 64).
    const size_t positions[] = { 0, 15, 16, 31, 32, 48, 64 };
    for (size_t pi = 0; pi < sizeof(positions) / sizeof(positions[0]); pi++) {
        size_t pos = positions[pi];
        for (unsigned b = 0; b < 256; b++) {
            char* s = buffer + 1; // unaligned
            for (size_t i = 0; i < 65; i++)
                s[i] = static_cast<char>((i & 1) ? 0xA9 : 0xC3); // UTF-8 U+00E9
            s[pos] = static_cast<char>(b);

            StringBuffer sb;
            Writer<StringBuffer> writer(sb);
            writer.String(s, 65);

            char* ep = expected;
            *ep++ = '\"';
            for (size_t i = 0; i < 65; i++) {
                unsigned char uc = static_cast<unsigned char>(s[i]);
                if (uc == '\"') { *ep++ = '\\'; *ep++ = '\"'; }
                else if (uc == '\\') { *ep++ = '\\'; *ep++ = '\\'; }
                else if (uc == '\b') { *ep++ = '\\'; *ep++ = 'b'; }
                else if (uc == '\f') { *ep++ = '\\'; *ep++ = 'f'; }
                else if (uc == '\n') { *ep++ = '\\'; *ep++ = 'n'; }
                else if (uc == '\r') { *ep++ = '\\'; *ep++ = 'r'; }
                else if (uc == '\t') { *ep++ = '\\'; *ep++ = 't'; }
                else if (uc < 0x20) {
                    *ep++ = '\\';
                    *ep++ = 'u';
                    *ep++ = '0';
                    *ep++ = '0';
                    *ep++ = hexDigits[uc >> 4];
                    *ep++ = hexDigits[uc & 0xF];
                }
                else {
                    *ep++ = static_cast<char>(uc);
                }
            }
            *ep++ = '\"';
            const size_t expLen = static_cast<size_t>(ep - expected);

            EXPECT_EQ(expLen, sb.GetSize()) << "pos=" << pos << " b=" << b;
            EXPECT_EQ(0, memcmp(expected, sb.GetString(), expLen)) << "pos=" << pos << " b=" << b;
        }
    }
}

#ifdef __GNUC__
RAPIDJSON_DIAG_POP
#endif
