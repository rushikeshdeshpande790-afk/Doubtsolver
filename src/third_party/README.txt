Third-Party Header-Only Libraries
=================================

Please place the following two single-header C++ libraries in this directory (`src/third_party/`):

1. cpp-httplib (`httplib.h`)
   - Repository: https://github.com/yhirose/cpp-httplib
   - Direct raw file: https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h
   - Save as: src/third_party/httplib.h

2. nlohmann/json (`json.hpp`)
   - Repository: https://github.com/nlohmann/json
   - Direct raw file: https://raw.githubusercontent.com/nlohmann/json/develop/single_include/nlohmann/json.hpp
   - Releases page: https://github.com/nlohmann/json/releases
   - Save as: src/third_party/json.hpp

Quick download commands (Linux / macOS / Git Bash):
  curl -L -o src/third_party/httplib.h https://raw.githubusercontent.com/yhirose/cpp-httplib/master/httplib.h
  curl -L -o src/third_party/json.hpp https://raw.githubusercontent.com/nlohmann/json/develop/single_include/nlohmann/json.hpp
