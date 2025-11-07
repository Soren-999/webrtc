/*
 *  Copyright 2023 The WebRTC project authors. All Rights Reserved.
 *
 *  Use of this source code is governed by a BSD-style license
 *  that can be found in the LICENSE file in the root of the source
 *  tree. An additional intellectual property rights grant can be found
 *  in the file PATENTS.  All contributing project authors may
 *  be found in the AUTHORS file in the root of the source tree.
 */

#include "api/environment/environment_factory.h"

#include <memory>
#include <optional>
#include <utility>

#include "absl/base/nullability.h"
#include "api/environment/deprecated_global_field_trials.h"
#include "api/environment/environment.h"
#include "api/field_trials_view.h"
#include "api/make_ref_counted.h"
#include "api/ref_counted_base.h"
#include "api/rtc_event_log/rtc_event_log.h"
#include "api/scoped_refptr.h"
#include "api/task_queue/default_task_queue_factory.h"
#include "api/task_queue/task_queue_factory.h"
#include "rtc_base/checks.h"
#include "system_wrappers/include/clock.h"

namespace webrtc {

template <typename T>
void EnvironmentFactory::Store(absl_nonnull std::unique_ptr<T> value) {
  struct StorageNode : RefCountedBase {
   public:
    StorageNode(absl_nullable scoped_refptr<const RefCountedBase> parent,
                absl_nonnull std::unique_ptr<T> value)
        : parent_(std::move(parent)), value_(std::move(value)) {}

    StorageNode(const StorageNode&) = delete;
    StorageNode& operator=(const StorageNode&) = delete;

    ~StorageNode() override = default;

   private:
    absl_nullable scoped_refptr<const RefCountedBase> parent_;
    absl_nonnull std::unique_ptr<T> value_;
  };

  // Utilities provided with ownership form a tree:
  // Root is nullptr, each node keeps an ownership of one utility.
  // Each child node has a link to the parent, but parent is unaware of its
  // children. Each `EnvironmentFactory` and `Environment` keep a reference to a
  // 'leaf_' - node with the last provided utility. This way `Environment` keeps
  // ownership of a single branch of the storage tree with each used utiltity
  // owned by one of the nodes on that branch.
  storage_ =
      make_ref_counted<StorageNode>(std::move(storage_), std::move(value));
}

EnvironmentFactory::EnvironmentFactory(const Environment& env)
    : pointers_(env.storage_),
      storage_(env.storage_),
      field_trials_(&env.field_trials()),
      clock_(&env.clock()),
      task_queue_factory_(&env.task_queue_factory()),
      event_log_(&env.event_log()) {}

void EnvironmentFactory::Set(
    absl_nullable std::unique_ptr<const FieldTrialsView> utility) {
  if (utility != nullptr) {
    field_trials_ = utility.get();
    Store(std::move(utility));
    pointers_ = nullptr;
  }
}

void EnvironmentFactory::Set(absl_nullable std::unique_ptr<Clock> utility) {
  if (utility != nullptr) {
    clock_ = utility.get();
    Store(std::move(utility));
    pointers_ = nullptr;
  }
}

void EnvironmentFactory::Set(
    absl_nullable std::unique_ptr<TaskQueueFactory> utility) {
  if (utility != nullptr) {
    task_queue_factory_ = utility.get();
    Store(std::move(utility));
    pointers_ = nullptr;
  }
}

void EnvironmentFactory::Set(
    absl_nullable std::unique_ptr<RtcEventLog> utility) {
  if (utility != nullptr) {
    event_log_ = utility.get();
    Store(std::move(utility));
    pointers_ = nullptr;
  }
}

Environment EnvironmentFactory::Create() const {
  if (pointers_ == nullptr) {
    CreateDefaults();
  }
  RTC_DCHECK(pointers_);
  return Environment(pointers_);
}

void EnvironmentFactory::CreateDefaults() const {
  RTC_DCHECK(!pointers_);

  struct OwnedPointers : public Environment::PointerContainer {
    std::optional<DeprecatedGlobalFieldTrials> default_field_trials;
    std::unique_ptr<TaskQueueFactory> default_task_queue_factory;
    RtcEventLogNull default_event_log;
  };
  auto pointers = make_ref_counted<OwnedPointers>();
  pointers->storage = storage_;

  if (field_trials_ == nullptr) {
    pointers->default_field_trials.emplace();
    pointers->field_trials = &*pointers->default_field_trials;
  } else {
    pointers->field_trials = field_trials_;
  }

  if (clock_ == nullptr) {
    pointers->clock = Clock::GetRealTimeClock();
  } else {
    pointers->clock = clock_;
  }

  if (task_queue_factory_ == nullptr) {
    pointers->default_task_queue_factory =
        CreateDefaultTaskQueueFactory(pointers->field_trials);
    pointers->task_queue_factory = pointers->default_task_queue_factory.get();
  } else {
    pointers->task_queue_factory = task_queue_factory_;
  }

  if (event_log_ == nullptr) {
    pointers->event_log = &pointers->default_event_log;
  } else {
    pointers->event_log = event_log_;
  }

  pointers_ = std::move(pointers);
}

}  // namespace webrtc
