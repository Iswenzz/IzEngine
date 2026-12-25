#include "Engine/Core/Tests/Base.hpp"

#include "Engine/Core/Utils/StringUtils.hpp"

using namespace IzEngine;
using Codes = std::vector<uint32_t>;

TEST(StringUtils, ReadsUTF8)
{
	EXPECT_EQ(StringUtils::Codepoints("Az"), (Codes{ 'A', 'z' }));
	EXPECT_EQ(StringUtils::Codepoints("\xC3\xA9\xE2\x82\xAC\xF0\x9F\x98\x80"), (Codes{ 0xE9, 0x20AC, 0x1F600 }));
}

TEST(StringUtils, TakesWhatIsNoUTF8ByTheByte)
{
	EXPECT_EQ(StringUtils::Codepoints("caf\xE9"), (Codes{ 'c', 'a', 'f', 0xE9 }));
	EXPECT_EQ(StringUtils::Codepoints("\xE9t\xE9"), (Codes{ 0xE9, 't', 0xE9 }));
	EXPECT_EQ(StringUtils::Codepoints("\x93it\x92s\x94"), (Codes{ 0x201C, 'i', 't', 0x2019, 's', 0x201D }));
	EXPECT_EQ(StringUtils::Codepoints("\xE2\x82"), (Codes{ 0xE2, 0x201A }));
	EXPECT_EQ(StringUtils::Codepoints("\xFF\x80"), (Codes{ 0xFF, 0x20AC }));
}
