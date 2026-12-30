// Copyright 2026 The Rekey Authors. Distributed under the license in /LICENSE.
// The optional feature profile is selected by protobuf reflection so this
// same synthetic corpus and harness can also be compiled at the v0.1 base.

#include <algorithm>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "absl/flags/flag.h"
#include "absl/log/check.h"
#include "base/file/temp_dir.h"
#include "base/init_mozc.h"
#include "base/system_util.h"
#include "converter/quality_regression_util.h"
#include "data_manager/oss/oss_data_manager.h"
#include "engine/engine.h"
#include "protocol/config.pb.h"

ABSL_FLAG(std::string, cohort, "normal", "normal, feature, or private");
ABSL_FLAG(std::string, corpus, "", "Checked-in synthetic TSV file");
ABSL_FLAG(int, repeats, 8, "Warm conversion measurements per row");

namespace {
using mozc::config::Config;
using mozc::quality_regression::QualityRegressionUtil;
using Clock = std::chrono::steady_clock;

double Milliseconds(Clock::duration elapsed) {
  return std::chrono::duration<double, std::milli>(elapsed).count();
}
double Percentile(std::vector<double> times, std::size_t per_hundred) {
  std::sort(times.begin(), times.end());
  const std::size_t rank = (per_hundred * times.size() + 99) / 100;
  return times[rank - 1];
}
}  // namespace

int main(int argc, char** argv) {
  mozc::InitMozc(argv[0], &argc, &argv);
  const auto profile = mozc::TempDirectory::Default().CreateTempDirectory();
  CHECK_OK(profile);
  mozc::SystemUtil::SetUserProfileDirectory(profile->path());
  const std::string cohort = absl::GetFlag(FLAGS_cohort);
  const int repeats = absl::GetFlag(FLAGS_repeats);
  CHECK(cohort == "normal" || cohort == "feature" || cohort == "private");
  CHECK_GT(repeats, 0);
  CHECK_LE(repeats, 100);
  CHECK(!absl::GetFlag(FLAGS_corpus).empty());

  const auto engine_start = Clock::now();
  auto engine = mozc::Engine::CreateEngine(
      std::make_unique<mozc::oss::OssDataManager>());
  CHECK_OK(engine);
  const double engine_ms = Milliseconds(Clock::now() - engine_start);
  QualityRegressionUtil util((*engine)->GetConverter());
  Config cfg;
  cfg.set_use_zenz_live_correction(false);
  cfg.set_use_history_suggest(false);
  cfg.set_history_learning_level(Config::NO_HISTORY);
  cfg.set_incognito_mode(cohort == "private");
  const auto* level = cfg.GetDescriptor()->FindFieldByName("rekey_correction_level");
  if (level != nullptr) {
    cfg.GetReflection()->SetUInt32(&cfg, level, cohort == "feature" ? 2 : 0);
  }
  util.SetConfig(cfg);

  std::vector<QualityRegressionUtil::TestItem> rows;
  CHECK_OK(QualityRegressionUtil::ParseFile(absl::GetFlag(FLAGS_corpus), &rows));
  CHECK(!rows.empty());
  std::cout << "#cohort\t" << cohort << "\tlevel_field=" << (level != nullptr)
            << "\trows=" << rows.size() << "\tengine_init_ms=" << engine_ms
            << "\tmeasured_samples=" << rows.size() * repeats << '\n';
  std::cout << "scenario\tpass\ttop_candidate\tfirst_ms\twarm_p50_ms\t"
               "warm_p95_ms\twarm_max_ms\n";
  std::vector<double> all_times;
  for (const auto& row : rows) {
    std::string value;
    auto start = Clock::now();
    const auto status = util.ConvertAndTest(row, &value);
    const double first = Milliseconds(Clock::now() - start);
    CHECK_OK(status);
    std::vector<double> times;
    for (int i = 0; i < repeats; ++i) {
      std::string next_value;
      start = Clock::now();
      const auto next = util.ConvertAndTest(row, &next_value);
      times.push_back(Milliseconds(Clock::now() - start));
      CHECK_OK(next);
      CHECK(next_value == value && next.value() == status.value())
          << "Non-deterministic result in a no-learning synthetic scenario";
    }
    all_times.insert(all_times.end(), times.begin(), times.end());
    std::cout << row.label << '\t' << (status.value() ? "yes" : "no") << '\t'
              << value << '\t' << first << '\t' << Percentile(times, 50)
              << '\t' << Percentile(times, 95) << '\t'
              << *std::max_element(times.begin(), times.end()) << '\n';
  }
  std::cout << "#aggregate\t" << Percentile(all_times, 50) << '\t'
            << Percentile(all_times, 95) << '\t'
            << *std::max_element(all_times.begin(), all_times.end()) << '\n';
}
