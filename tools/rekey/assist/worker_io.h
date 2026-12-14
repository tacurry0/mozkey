// Copyright 2026. Distributed under the project's BSD-3-Clause license.
#ifndef REKEY_ASSIST_WORKER_IO_H_
#define REKEY_ASSIST_WORKER_IO_H_

#include <cstdio>
#include <string>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif

namespace rekey {
// One request per process, on inherited anonymous pipes. No command-line
// content, terminal echo, filenames in requests, temp files or diagnostics.
inline bool Read(std::string& input, size_t limit) {
#ifdef _WIN32
  if (_setmode(_fileno(stdin), _O_BINARY) < 0 ||
      _setmode(_fileno(stdout), _O_BINARY) < 0)
    return false;
#endif
  input.resize(limit + 1);
  const size_t bytes = fread(input.data(), 1, input.size(), stdin);
  if (bytes == 0 || bytes > limit || !feof(stdin) || ferror(stdin))
    return false;
  input.resize(bytes);
  return true;
}

inline int Reply(const std::string& output) {
  if (output.empty() || output.size() > 16384 ||
      output.find('\0') != std::string::npos)
    return 3;
  return fwrite(output.data(), 1, output.size(), stdout) == output.size() &&
                 fflush(stdout) == 0
             ? 0
             : 4;
}
}  // namespace rekey
#endif
