// Copyright 2019 The Amber Authors.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or parseried.
// See the License for the specific language governing permissions and
// limitations under the License.

#include <map>
#include <string>
#include <utility>
#include <vector>

#include "gtest/gtest.h"
#include "src/amberscript/parser.h"

namespace amber {
namespace amberscript {
namespace {

// Test delegate for pipeline-cache tests.
class PipelineCacheTestDelegate : public amber::Delegate {
 public:
  void AddFile(const std::string& path, std::vector<char> data) {
    files_[path] = std::move(data);
  }

  void SetLoadFailure(const std::string& error) { load_failure_ = error; }

  void Log(const std::string&) override {}
  bool LogGraphicsCalls() const override { return false; }
  bool LogGraphicsCallsTime() const override { return false; }
  uint64_t GetTimestampNs() const override { return 0; }
  bool LogExecuteCalls() const override { return false; }

  Result LoadBufferData(const std::string,
                        BufferDataFileType,
                        BufferInfo*) const override {
    return Result("PipelineCacheTestDelegate::LoadBufferData not implemented");
  }

  Result LoadFile(const std::string file_name,
                  std::vector<char>* buffer) const override {
    if (!load_failure_.empty()) {
      return Result(load_failure_);
    }

    auto it = files_.find(file_name);
    if (it == files_.end()) {
      return Result("test file not found: " + file_name);
    }

    *buffer = it->second;
    return {};
  }

 private:
  std::map<std::string, std::vector<char>> files_;
  std::string load_failure_;
};

// Test fixure alias
using AmberScriptParserPipelineCacheTest = testing::Test;

// Reusable valid compute body with a pipeline-cache command.
const char* kComputeShaderAndPipeline = R"(
SHADER compute cs GLSL
#version 430
layout(local_size_x = 1) in;
void main() {}
END
PIPELINE compute p
    ATTACH cs
    USE_PIPELINE_CACHE cache
END
)";

// Test Cases:
// A. Complete byte preservation.
TEST_F(AmberScriptParserPipelineCacheTest, LoadsBinaryDataExactly) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin",
                   {static_cast<char>(0x00), static_cast<char>(0x01),
                    static_cast<char>(0x7f), static_cast<char>(0x80),
                    static_cast<char>(0xff)});

  Parser parser(&delegate);
  Result r = parser.Parse("PIPELINE_CACHE cache FILE cache.bin");
  ASSERT_TRUE(r.IsSuccess()) << r.Error();

  auto script = parser.GetScript();
  auto* cache = script->GetPipelineCacheData("cache");

  ASSERT_NE(nullptr, cache);
  EXPECT_EQ("cache", cache->GetName());
  EXPECT_EQ("cache.bin", cache->GetFilePath());
  EXPECT_EQ((std::vector<uint8_t>{0x00, 0x01, 0x7f, 0x80, 0xff}),
            cache->GetData());
}

// B. Quoted path containing a directory and spaces.
TEST_F(AmberScriptParserPipelineCacheTest, LoadsQuotedFilePath) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache files/compute cache.bin",
                   {static_cast<char>(0x10), static_cast<char>(0x20),
                    static_cast<char>(0x30)});

  Parser parser(&delegate);
  Result r = parser.Parse(
      R"(PIPELINE_CACHE cache FILE "cache files/compute cache.bin")");
  ASSERT_TRUE(r.IsSuccess()) << r.Error();

  auto script = parser.GetScript();
  auto* cache = script->GetPipelineCacheData("cache");

  ASSERT_NE(nullptr, cache);
  EXPECT_EQ("cache files/compute cache.bin", cache->GetFilePath());
  EXPECT_EQ((std::vector<uint8_t>{0x10, 0x20, 0x30}), cache->GetData());
}

// C. Missing cache name.
TEST_F(AmberScriptParserPipelineCacheTest, RejectsMissingCacheName) {
  PipelineCacheTestDelegate delegate;
  Parser parser(&delegate);

  Result r = parser.Parse("PIPELINE_CACHE");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: PIPELINE_CACHE missing name", r.Error());
}

// D. Missing FILE keyword.
TEST_F(AmberScriptParserPipelineCacheTest, RejectsMissingFileKeyword) {
  PipelineCacheTestDelegate delegate;
  Parser parser(&delegate);

  Result r = parser.Parse("PIPELINE_CACHE cache cache.bin");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: PIPELINE_CACHE expected FILE", r.Error());
}

// E. Missing file path.
TEST_F(AmberScriptParserPipelineCacheTest, RejectsMissingFilePath) {
  PipelineCacheTestDelegate delegate;

  Parser parser(&delegate);

  Result r = parser.Parse("PIPELINE_CACHE cache FILE");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: PIPELINE_CACHE missing file path", r.Error());
}

// F. Extra token after the declaration.
TEST_F(AmberScriptParserPipelineCacheTest,
       RejectsExtraPipelineCacheDeclarationToken) {
  PipelineCacheTestDelegate delegate;
  Parser parser(&delegate);

  Result r = parser.Parse("PIPELINE_CACHE cache FILE cache.bin EXTRA");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: extra parameters after PIPELINE_CACHE command: EXTRA",
            r.Error());
}

// G. No delegate is available to load the external file.
TEST_F(AmberScriptParserPipelineCacheTest, RejectsMissingFileLoadingDelegate) {
  Parser parser;

  Result r = parser.Parse("PIPELINE_CACHE cache FILE cache.bin");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: missing delegate for loading pipeline cache file", r.Error());
}

// H. Delegate reports a file-loading failure.
TEST_F(AmberScriptParserPipelineCacheTest, PropagatesDelegateLoadFailure) {
  PipelineCacheTestDelegate delegate;
  delegate.SetLoadFailure("synthetic cache load failure");

  Parser parser(&delegate);
  Result r = parser.Parse("PIPELINE_CACHE cache FILE cache.bin");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: synthetic cache load failure", r.Error());
}

// I. The external file exists but contains no data.
TEST_F(AmberScriptParserPipelineCacheTest, RejectsEmptyFile) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin", std::vector<char>{});

  Parser parser(&delegate);
  Result r = parser.Parse("PIPELINE_CACHE cache FILE cache.bin");

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("1: pipeline cache file is empty: cache.bin", r.Error());
}

// J. Two top-level cache resources use the same name.
TEST_F(AmberScriptParserPipelineCacheTest, RejectsDuplicatePipelineCacheName) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("first.bin", {static_cast<char>(0x01)});
  delegate.AddFile("second.bin", {static_cast<char>(0x02)});

  const std::string input =
      "PIPELINE_CACHE cache FILE first.bin\n"
      "PIPELINE_CACHE cache FILE second.bin";

  Parser parser(&delegate);
  Result r = parser.Parse(input);

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("2: duplicate pipeline cache name provided", r.Error());
}

// K. A valid compute pipeline selects the named cache.
TEST_F(AmberScriptParserPipelineCacheTest, SelectsPipelineCacheForPipeline) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin",
                   {static_cast<char>(0x01), static_cast<char>(0x02)});

  std::string input = "PIPELINE_CACHE cache FILE cache.bin\n";
  input += kComputeShaderAndPipeline;

  Parser parser(&delegate);
  Result r = parser.Parse(input);
  ASSERT_TRUE(r.IsSuccess()) << r.Error();

  auto script = parser.GetScript();

  auto* cache = script->GetPipelineCacheData("cache");
  auto* pipeline = script->GetPipeline("p");

  ASSERT_NE(nullptr, cache);
  ASSERT_NE(nullptr, pipeline);
  EXPECT_EQ(cache, pipeline->GetPipelineCacheData());
}

// L. Pipeline selects a cache name that has not been declared.
TEST_F(AmberScriptParserPipelineCacheTest,
       RejectsUnknownPipelineCacheSelection) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin", {static_cast<char>(0x01)});

  const std::string input = R"(PIPELINE_CACHE cache FILE cache.bin
SHADER compute cs GLSL
#version 430
layout(local_size_x = 1) in;
void main() {}
END
PIPELINE compute p
  ATTACH cs
  USE_PIPELINE_CACHE missing
END
)";

  Parser parser(&delegate);
  Result r = parser.Parse(input);

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("9: unknown pipeline cache: missing", r.Error());
}

// M. USE_PIPELINE_CACHE is present but has no cache name.
//
// The test input intentionally ends immediately after USE_PIPELINE_CACHE.
// This prevents the tokenizer from moving to the next line before reporting
// the error and keeps the expected diagnostic line at line 9.
TEST_F(AmberScriptParserPipelineCacheTest,
       RejectsMissingPipelineCacheSelectionName) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin", {static_cast<char>(0x01)});

  const std::string input = R"(PIPELINE_CACHE cache FILE cache.bin
SHADER compute cs GLSL
#version 430
layout(local_size_x = 1) in;
void main() {}
END
PIPELINE compute p
  ATTACH cs
  USE_PIPELINE_CACHE)";

  Parser parser(&delegate);
  Result r = parser.Parse(input);

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("9: USE_PIPELINE_CACHE missing cache name", r.Error());
}

// N. Extra token after USE_PIPELINE_CACHE.
TEST_F(AmberScriptParserPipelineCacheTest,
       RejectsExtraPipelineCacheSelectionToken) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin", {static_cast<char>(0x01)});

  const std::string input = R"(PIPELINE_CACHE cache FILE cache.bin
SHADER compute cs GLSL
#version 430
layout(local_size_x = 1) in;
void main() {}
END
PIPELINE compute p
  ATTACH cs
  USE_PIPELINE_CACHE cache EXTRA
END
)";

  Parser parser(&delegate);
  Result r = parser.Parse(input);

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("9: extra parameters after USE_PIPELINE_CACHE command: EXTRA",
            r.Error());
}

// O. A pipeline block explicitly selects a cache more than once.
TEST_F(AmberScriptParserPipelineCacheTest,
       RejectsMultiplePipelineCacheSelections) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin", {static_cast<char>(0x01)});

  const std::string input = R"(PIPELINE_CACHE cache FILE cache.bin
SHADER compute cs GLSL
#version 430
layout(local_size_x = 1) in;
void main() {}
END
PIPELINE compute p
  ATTACH cs
  USE_PIPELINE_CACHE cache
  USE_PIPELINE_CACHE cache
END
)";

  Parser parser(&delegate);
  Result r = parser.Parse(input);

  ASSERT_FALSE(r.IsSuccess());
  EXPECT_EQ("10: multiple USE_PIPELINE_CACHE commands in one pipeline block",
            r.Error());
}

// P. A derived pipeline inherits its parent's selected cache.
TEST_F(AmberScriptParserPipelineCacheTest,
       DerivedPipelineInheritsPipelineCache) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache.bin",
                   {static_cast<char>(0x01), static_cast<char>(0x02)});

  std::string input = "PIPELINE_CACHE cache FILE cache.bin\n";
  input += kComputeShaderAndPipeline;
  input += R"(
DERIVE_PIPELINE child FROM p
END
)";

  Parser parser(&delegate);
  Result r = parser.Parse(input);
  ASSERT_TRUE(r.IsSuccess()) << r.Error();

  auto script = parser.GetScript();

  auto* cache = script->GetPipelineCacheData("cache");
  auto* parent = script->GetPipeline("p");
  auto* child = script->GetPipeline("child");

  ASSERT_NE(nullptr, cache);
  ASSERT_NE(nullptr, parent);
  ASSERT_NE(nullptr, child);

  EXPECT_EQ(cache, parent->GetPipelineCacheData());
  EXPECT_EQ(cache, child->GetPipelineCacheData());
  EXPECT_EQ(parent->GetPipelineCacheData(), child->GetPipelineCacheData());
}

// Q. A derived pipeline can override the cache inherited from its parent.
TEST_F(AmberScriptParserPipelineCacheTest,
       DerivedPipelineOverridesPipelineCache) {
  PipelineCacheTestDelegate delegate;
  delegate.AddFile("cache_a.bin",
                   {static_cast<char>(0x0a), static_cast<char>(0x0b)});
  delegate.AddFile("cache_b.bin",
                   {static_cast<char>(0x1a), static_cast<char>(0x1b)});

  const std::string input = R"(PIPELINE_CACHE cache_a FILE cache_a.bin
PIPELINE_CACHE cache_b FILE cache_b.bin
SHADER compute cs GLSL
#version 430
layout(local_size_x = 1) in;
void main() {}
END
PIPELINE compute parent
  ATTACH cs
  USE_PIPELINE_CACHE cache_a
END
DERIVE_PIPELINE child FROM parent
  USE_PIPELINE_CACHE cache_b
END
)";

  Parser parser(&delegate);
  Result r = parser.Parse(input);
  ASSERT_TRUE(r.IsSuccess()) << r.Error();

  auto script = parser.GetScript();

  auto* cache_a = script->GetPipelineCacheData("cache_a");
  auto* cache_b = script->GetPipelineCacheData("cache_b");
  auto* parent = script->GetPipeline("parent");
  auto* child = script->GetPipeline("child");

  ASSERT_NE(nullptr, cache_a);
  ASSERT_NE(nullptr, cache_b);
  ASSERT_NE(nullptr, parent);
  ASSERT_NE(nullptr, child);

  EXPECT_NE(cache_a, cache_b);
  EXPECT_EQ(cache_a, parent->GetPipelineCacheData());
  EXPECT_EQ(cache_b, child->GetPipelineCacheData());

  // The override must not modify the parent.
  EXPECT_NE(parent->GetPipelineCacheData(), child->GetPipelineCacheData());
}

}  // namespace
}  // namespace amberscript
}  // namespace amber
