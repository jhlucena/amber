// Copyright 2026 The Amber Authors.
//
// Licensed under the Apache License, Version 2.0 (the "License");
// you may not use this file except in compliance with the License.
// You may obtain a copy of the License at
//
//     http://www.apache.org/licenses/LICENSE-2.0
//
// Unless required by applicable law or agreed to in writing, software
// distributed under the License is distributed on an "AS IS" BASIS,
// WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
// See the License for the specific language governing permissions and
// limitations under the License.

#ifndef SRC_PIPELINE_CACHE_DATA_H_
#define SRC_PIPELINE_CACHE_DATA_H_

#include <cstdint>
#include <string>
#include <utility>
#include <vector>

namespace amber {

/// Stores opaque pipeline-cache data described in an AmberScript.
class PipelineCacheData {
 public:
  explicit PipelineCacheData(const std::string& name);
  ~PipelineCacheData();

  const std::string& GetName() const { return name_; }

  void SetFilePath(const std::string& path) { file_path_ = path; }
  const std::string& GetFilePath() const { return file_path_; }

  void SetData(std::vector<uint8_t>&& data) { data_ = std::move(data); }
  const std::vector<uint8_t>& GetData() const { return data_; }

 private:
  std::string name_;
  std::string file_path_;
  std::vector<uint8_t> data_;
};

}  // namespace amber

#endif  // SRC_PIPELINE_CACHE_DATA_H_
