// Copyright 2026. SPDX-License-Identifier: BSD-3-Clause
#ifndef MOZC_GUI_CONFIG_DIALOG_REKEY_ENGLISH_BATCH_H_
#define MOZC_GUI_CONFIG_DIALOG_REKEY_ENGLISH_BATCH_H_
#include <algorithm>
#include <cstddef>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include <QComboBox>
#include <QSignalBlocker>
#include <QTableWidget>
namespace mozc::gui::english_batch {
enum class ImportPolicy { kKeepExisting, kUpdateMatching, kReplaceAll };
template <typename Entry>
struct ImportPlan {
  std::vector<Entry> rows;
  size_t added=0, unchanged=0, conflicts_kept=0, updated=0, removed=0;
};
template <typename Entry>
std::optional<ImportPlan<Entry>> PlanImport(
    const std::vector<Entry>& current,const std::vector<Entry>& incoming,
    ImportPolicy policy){
  if(current.size()>4096||incoming.size()>4096)return std::nullopt;
  ImportPlan<Entry> plan;
  std::map<std::string,size_t> index;
  for(size_t i=0;i<current.size();++i)
    if(!index.emplace(current[i].input(),i).second)return std::nullopt;
  std::set<std::string> incoming_keys;
  for(const auto& entry:incoming)
    if(!incoming_keys.insert(entry.input()).second)return std::nullopt;
  if(policy==ImportPolicy::kReplaceAll){
    plan.rows=incoming;plan.removed=current.size();plan.added=incoming.size();
    return plan;
  }
  plan.rows=current;
  for(const auto& entry:incoming){
    const auto it=index.find(entry.input());
    if(it==index.end()){
      if(plan.rows.size()>=4096)return std::nullopt;
      index.emplace(entry.input(),plan.rows.size());plan.rows.push_back(entry);++plan.added;continue;
    }
    auto& old=plan.rows[it->second];
    if(old.preferred()==entry.preferred()&&old.behavior()==entry.behavior()&&old.enabled()==entry.enabled()){
      // Identical imported content never turns a managed row into a custom row.
      ++plan.unchanged;continue;
    }
    if(policy==ImportPolicy::kKeepExisting){++plan.conflicts_kept;continue;}
    old=entry;++plan.updated;
  }
  return plan;
}

// Edit only explicitly selected visible rows. Validate the entire batch before
// changing any cell; keep input/preferred strings and row ordering untouched.
// Caller updates existing managed-preset bookkeeping for each changed row.
template<typename OnChanged>
std::optional<size_t> ApplySelection(
    QTableWidget* table,const std::vector<int>& rows,
    std::optional<int> behavior,std::optional<bool> enabled,OnChanged changed){
  if(!table||rows.empty()||table->rowCount()>4096||
     behavior.has_value()==enabled.has_value()||
     (behavior&&(*behavior<0||*behavior>1)))return std::nullopt;
  std::set<int> seen;
  for(int i:rows){
    if(i<0||i>=table->rowCount()||table->isRowHidden(i)||!seen.insert(i).second||
       !table->item(i,0)||!table->item(i,1)||!table->item(i,3)||
       !qobject_cast<QComboBox*>(table->cellWidget(i,2))||
       !table->item(i,4))return std::nullopt;
    auto* mode=qobject_cast<QComboBox*>(table->cellWidget(i,2));
    if(mode->count()!=2||mode->currentIndex()<0)return std::nullopt;
  }
  size_t count=0;
  const QSignalBlocker table_blocker(table);
  for(int i:rows){
    auto* mode=qobject_cast<QComboBox*>(table->cellWidget(i,2));
    auto* item=table->item(i,3);
    if(behavior){
      if(mode->currentIndex()==*behavior)continue;
      const QSignalBlocker combo_blocker(mode);mode->setCurrentIndex(*behavior);
    }else{
      const auto check=*enabled?Qt::Checked:Qt::Unchecked;
      if(item->checkState()==check)continue;
      item->setCheckState(check);
    }
    changed(i);++count;
  }
  return count;
}
}  // namespace mozc::gui::english_batch
#endif
