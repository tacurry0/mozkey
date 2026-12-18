// Copyright 2026. Distributed under the project's BSD-3-Clause license.
// In-memory signed little-endian 16 kHz mono PCM. No device or file input.
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "whisper.h"
#include "worker_io.h"

int main(int argc, char**) {
  std::string input;
  if (argc != 1 || !rekey::Read(input, 30 * 16000 * 2) ||
      input.size() < 16000 || (input.size() % 2))
    return 1;
  std::vector<float> pcm(input.size() / 2);
  double energy = 0;
  for (size_t i = 0; i < pcm.size(); ++i) {
    uint16_t pair = static_cast<uint8_t>(input[2 * i]) |
                    (static_cast<uint8_t>(input[2 * i + 1]) << 8);
    pcm[i] = static_cast<int16_t>(pair) / 32768.0f;
    energy += pcm[i] * pcm[i];
  }
  // Prevent silence being turned into a hallucinated transcript.
  if (energy / pcm.size() < 1.0e-6) return 3;
  whisper_log_set([](ggml_log_level, const char*, void*) {}, nullptr);
  auto setup = whisper_context_default_params();
  setup.use_gpu = false;
  std::unique_ptr<whisper_context, decltype(&whisper_free)> ctx(
      whisper_init_from_file_with_params("ggml-small-q5_1.bin", setup), whisper_free);
  if (!ctx) return 2;
  auto options = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
  options.language = "ja";
  options.translate = false;
  options.n_threads = 3;
  options.no_context = true;
  options.print_special = options.print_progress = false;
  options.print_realtime = options.print_timestamps = false;
  options.suppress_blank = true;
  options.temperature_inc = 0;
  if (whisper_full(ctx.get(), options, pcm.data(), pcm.size()) != 0) return 3;
  std::string result;
  for (int i = 0; i < whisper_full_n_segments(ctx.get()); ++i) {
    if (whisper_full_get_segment_no_speech_prob(ctx.get(), i) >= 0.6f) continue;
    result += whisper_full_get_segment_text(ctx.get(), i);
  }
  return rekey::Reply(result);
}
